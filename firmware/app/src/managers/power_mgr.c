/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Power & Fuel Gauge Manager (U8 Nordic nPM1300 + nrf_fuel_gauge EKF)
 *
 * Hardware & Algorithm Notes (rev13):
 *   - BUCK1 & LDO1 MUST remain permanently disabled (verified at boot).
 *   - dischg-limit-microamp = <200000> gives 0.22 mA/LSB IBAT resolution.
 *   - NTC is disabled (Pin 18 -> GND, thermistor-ohms = <0>), so ambient
 *     temperature from SHT41 (falling back to nPM1300 die temp) feeds EKF.
 *   - Cadence adapts to SMF power state:
 *       USB_DOCKED     : 4 Hz (250 ms) for fast CC->CV->DONE & SoH learning
 *       ACTIVE         : 5 s
 *       WATCHFACE_IDLE : 60 s + nrf_fuel_gauge_idle_set() (~180 uA expected)
 */

#include "managers/power_mgr.h"
#include "managers/ble_mgr.h"
#include "managers/feedback_mgr.h"
#include "managers/flash_log.h"
#include "managers/sensor_mgr.h"
#include "managers/sports_mgr.h"
#include "managers/time_mgr.h"
#include "hal/lpm013m126a.h"

#include <math.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/mfd/npm13xx.h>
#include <zephyr/drivers/regulator.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/drivers/sensor/npm13xx_charger.h>
#include <zephyr/settings/settings.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/reboot.h>
#include <zephyr/sys/util.h>

#include <nrf_fuel_gauge.h>

#define FG_SETTINGS_KEY "sw/fg_state"

/* nPM1300 Register Offsets */
#define NPM_VBUS_BASE          0x02U
#define NPM_VBUS_OFFSET_STATUS 0x07U
#define NPM_BUCK_BASE          0x04U
#define NPM_BUCK_OFFSET_STATUS 0x34U
#define NPM_BUCK1_PWRGOOD_MASK 0x04U
#define NPM_BUCK2_PWRGOOD_MASK 0x40U
#define NPM_LDSW_BASE          0x08U
#define NPM_LDSW_OFFSET_STATUS 0x04U
#define NPM_LDSW1_ON_MASK      0x03U

/* nPM1300 BCHGCHARGESTATUS bits */
#define NPM13XX_CHG_COMPLETE_MASK BIT(1)
#define NPM13XX_CHG_TRICKLE_MASK  BIT(2)
#define NPM13XX_CHG_CC_MASK       BIT(3)
#define NPM13XX_CHG_CV_MASK       BIT(4)

static const struct device *const npm_mfd  = DEVICE_DT_GET(DT_NODELABEL(npm1300));
static const struct device *const npm_chg  = DEVICE_DT_GET(DT_NODELABEL(npm1300_charger));
static const struct device *const npm_regs = DEVICE_DT_GET(DT_NODELABEL(npm1300_regulators));

static const struct battery_model lipo_model = {
#include "battery_model.inc"
};

static K_MUTEX_DEFINE(pwr_mutex);
static uint8_t fg_state_buf[1024];
static bool fg_ready;
static int64_t fg_ref_uptime_ms;
static int32_t prev_raw_chg_status = -1;
static bool prev_vbus_known;
static bool prev_vbus_state;
static uint16_t saved_cycle_count;
static float saved_soh_pct = -100.0f;
static atomic_t force_next_pub;

static enum watch_power_state cur_pwr_state = WATCH_POWER_WATCHFACE_IDLE;
static struct watch_power_msg latest_pwr = {
	.vbus_present = false,
	.chg_state = WATCH_CHG_IDLE,
	.vbat_v = 3.85f,
	.ibat_ma = 0.0f,
	.soc_pct = 50.0f,
	.soh_pct = 100.0f,
	.tte_min = -1,
	.ttf_min = -1,
};

static void power_poll_work_fn(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(power_poll_work, power_poll_work_fn);

static enum watch_chg_state decode_chg_state(int32_t raw_status,
					     enum nrf_fuel_gauge_charge_state *out_fg_state)
{
	if ((raw_status & NPM13XX_CHG_COMPLETE_MASK) != 0) {
		*out_fg_state = NRF_FUEL_GAUGE_CHARGE_STATE_COMPLETE;
		return WATCH_CHG_COMPLETE;
	}
	if ((raw_status & NPM13XX_CHG_TRICKLE_MASK) != 0) {
		*out_fg_state = NRF_FUEL_GAUGE_CHARGE_STATE_TRICKLE;
		return WATCH_CHG_TRICKLE;
	}
	if ((raw_status & NPM13XX_CHG_CC_MASK) != 0) {
		*out_fg_state = NRF_FUEL_GAUGE_CHARGE_STATE_CC_LIMITED;
		return WATCH_CHG_CC;
	}
	if ((raw_status & NPM13XX_CHG_CV_MASK) != 0) {
		*out_fg_state = NRF_FUEL_GAUGE_CHARGE_STATE_CV;
		return WATCH_CHG_CV;
	}
	*out_fg_state = NRF_FUEL_GAUGE_CHARGE_STATE_IDLE;
	return WATCH_CHG_IDLE;
}

static int read_npm1300_telemetry(bool *vbus, float *vbat_v, float *ibat_a,
				  float *temp_c, int32_t *chg_status)
{
	uint8_t vbus_reg = 0U;
	int ret = mfd_npm13xx_reg_read(npm_mfd, NPM_VBUS_BASE, NPM_VBUS_OFFSET_STATUS, &vbus_reg);

	if (ret != 0) {
		return ret;
	}
	*vbus = (vbus_reg & BIT(0)) != 0U;

	ret = sensor_sample_fetch(npm_chg);
	if (ret < 0) {
		return ret;
	}

	struct sensor_value sv;

	(void)sensor_channel_get(npm_chg, SENSOR_CHAN_GAUGE_VOLTAGE, &sv);
	*vbat_v = (float)sv.val1 + ((float)sv.val2 * 1.0e-6f);

	(void)sensor_channel_get(npm_chg, SENSOR_CHAN_GAUGE_AVG_CURRENT, &sv);
	*ibat_a = (float)sv.val1 + ((float)sv.val2 * 1.0e-6f);

	(void)sensor_channel_get(npm_chg,
				 (enum sensor_channel)SENSOR_CHAN_NPM13XX_CHARGER_STATUS, &sv);
	*chg_status = sv.val1;

	/* Prefer SHT41 ambient temp on wrist; fall back to nPM1300 die temp or 25 C */
	float amb_c = 25.0f;

	if (sensor_mgr_get_cached_temp_c(&amb_c)) {
		*temp_c = amb_c;
	} else if (sensor_channel_get(npm_chg, SENSOR_CHAN_DIE_TEMP, &sv) == 0) {
		*temp_c = (float)sv.val1 + ((float)sv.val2 * 1.0e-6f);
	} else {
		*temp_c = 25.0f;
	}

	return 0;
}

static void maybe_save_fg_state(uint16_t cycle_count, float soh_pct, bool chg_just_completed)
{
	if (!IS_ENABLED(CONFIG_SETTINGS) || !fg_ready) {
		return;
	}
	if (nrf_fuel_gauge_state_size > sizeof(fg_state_buf)) {
		return;
	}

	bool should_save = chg_just_completed ||
			   (cycle_count != saved_cycle_count) ||
			   (fabsf(soh_pct - saved_soh_pct) >= 0.5f);

	if (!should_save) {
		return;
	}

	if (nrf_fuel_gauge_state_get(fg_state_buf, sizeof(fg_state_buf)) == 0) {
		if (settings_save_one(FG_SETTINGS_KEY, fg_state_buf,
				      nrf_fuel_gauge_state_size) == 0) {
			saved_cycle_count = cycle_count;
			saved_soh_pct = soh_pct;
		}
	}
}

static uint32_t next_poll_delay_ms(bool vbus_present)
{
	if (vbus_present || cur_pwr_state == WATCH_POWER_USB_DOCKED) {
		return 250U; /* 4 Hz on USB: power unconstrained, optimal SoH learning */
	}
	if (cur_pwr_state == WATCH_POWER_ACTIVE) {
		return 5000U;
	}
	return 60000U; /* 1/min in WATCHFACE_IDLE */
}

static void sample_and_update(bool force_publish)
{
	bool forced_req = atomic_cas(&force_next_pub, 1, 0);
	bool vbus = false;
	float vbat_v = 0.0f, ibat_a = 0.0f, temp_c = 25.0f;
	int32_t raw_chg = 0;

	if (read_npm1300_telemetry(&vbus, &vbat_v, &ibat_a, &temp_c, &raw_chg) != 0) {
		if (forced_req) {
			(void)atomic_set(&force_next_pub, 1);
		}
		return;
	}

	(void)k_mutex_lock(&pwr_mutex, K_FOREVER);

	bool vbus_changed = (!prev_vbus_known) || (vbus != prev_vbus_state);

	if (vbus_changed && fg_ready) {
		(void)nrf_fuel_gauge_ext_state_update(
			vbus ? NRF_FUEL_GAUGE_EXT_STATE_INFO_VBUS_CONNECTED
			     : NRF_FUEL_GAUGE_EXT_STATE_INFO_VBUS_DISCONNECTED,
			NULL);
	}
	prev_vbus_known = true;
	prev_vbus_state = vbus;

	enum nrf_fuel_gauge_charge_state fg_chg_state = NRF_FUEL_GAUGE_CHARGE_STATE_IDLE;
	enum watch_chg_state chg_state = decode_chg_state(raw_chg, &fg_chg_state);
	bool chg_changed = (raw_chg != prev_raw_chg_status);
	bool chg_just_completed = chg_changed && (chg_state == WATCH_CHG_COMPLETE);

	if (chg_changed && fg_ready) {
		union nrf_fuel_gauge_ext_state_info_data info = {
			.charge_state = fg_chg_state,
		};

		(void)nrf_fuel_gauge_ext_state_update(
			NRF_FUEL_GAUGE_EXT_STATE_INFO_CHARGE_STATE_CHANGE, &info);
	}
	prev_raw_chg_status = raw_chg;

	float soc = latest_pwr.soc_pct;
	float soh = latest_pwr.soh_pct;
	int32_t tte_min = -1;
	int32_t ttf_min = -1;

	if (fg_ready) {
		float dt_s = (float)k_uptime_delta(&fg_ref_uptime_ms) * 1.0e-3f;

		if (dt_s < 0.01f) {
			dt_s = 0.01f;
		}

		/* nrf_fuel_gauge sign convention: positive = discharging, negative = charging */
		float fg_i = -ibat_a;
		struct nrf_fuel_gauge_state_info st_info;

		memset(&st_info, 0, sizeof(st_info));
		if (nrf_fuel_gauge_process(vbat_v, fg_i, temp_c, dt_s, &soc, &st_info) == 0) {
			soc = CLAMP(soc, 0.0f, 100.0f);
			if (nrf_fuel_gauge_soh_get(&soh) == 0 && isfinite(soh)) {
				soh = CLAMP(soh, 0.0f, 100.0f);
			}
			if (fg_i >= 0.0f) {
				float tte_s = NAN;

				if (nrf_fuel_gauge_tte_get(&tte_s) == 0 &&
				    isfinite(tte_s) && tte_s >= 0.0f) {
					tte_min = (int32_t)roundf(tte_s / 60.0f);
				}
			} else {
				float ttf_s = NAN;

				if (nrf_fuel_gauge_ttf_get(&ttf_s) == 0 &&
				    isfinite(ttf_s) && ttf_s >= 0.0f) {
					ttf_min = (int32_t)roundf(ttf_s / 60.0f);
				}
			}

			maybe_save_fg_state(st_info.cycle_count, soh, chg_just_completed);

			/* Inform library when returning to 60s low-power idle/night sleep */
			if (!vbus && (cur_pwr_state == WATCH_POWER_WATCHFACE_IDLE ||
				      cur_pwr_state == WATCH_POWER_NIGHT_SLEEP)) {
				(void)nrf_fuel_gauge_idle_set(vbat_v, temp_c, 0.00018f);
			}
		}
	}

	int prev_soc_int = (int)roundf(latest_pwr.soc_pct);
	int new_soc_int  = (int)roundf(soc);
	bool soc_int_changed = (new_soc_int != prev_soc_int);

	latest_pwr.vbus_present = vbus;
	latest_pwr.chg_state    = chg_state;
	latest_pwr.vbat_v       = vbat_v;
	latest_pwr.ibat_ma      = ibat_a * 1000.0f; /* +mA = charging, -mA = discharging */
	latest_pwr.soc_pct      = soc;
	latest_pwr.soh_pct      = soh;
	latest_pwr.tte_min      = tte_min;
	latest_pwr.ttf_min      = ttf_min;

	struct watch_power_msg pub_copy = latest_pwr;
	bool do_pub = force_publish || forced_req || vbus_changed ||
		      chg_changed || soc_int_changed;

	(void)k_mutex_unlock(&pwr_mutex);

	if (soc_int_changed || force_publish || forced_req) {
		ble_mgr_notify_battery_level((uint8_t)CLAMP(new_soc_int, 0, 100));
	}
	if (do_pub) {
		(void)zbus_chan_pub(&chan_power, &pub_copy, K_MSEC(20));
	}
}

static void power_poll_work_fn(struct k_work *work)
{
	ARG_UNUSED(work);
	sample_and_update(false);
	(void)k_work_reschedule(&power_poll_work,
				K_MSEC(next_poll_delay_ms(latest_pwr.vbus_present)));
}

int power_mgr_init(void)
{
	if (!device_is_ready(npm_mfd) || !device_is_ready(npm_chg)) {
		return -ENODEV;
	}

	/* Verify rev13 hardware safety invariants: BUCK1 and LDO1 must be OFF */
	uint8_t buck_stat = 0U, ldsw_stat = 0U;

	if (mfd_npm13xx_reg_read(npm_mfd, NPM_BUCK_BASE, NPM_BUCK_OFFSET_STATUS, &buck_stat) == 0 &&
	    mfd_npm13xx_reg_read(npm_mfd, NPM_LDSW_BASE, NPM_LDSW_OFFSET_STATUS, &ldsw_stat) == 0) {
		if ((buck_stat & NPM_BUCK1_PWRGOOD_MASK) != 0U ||
		    (ldsw_stat & NPM_LDSW1_ON_MASK) != 0U) {
			printk("[PWR][ERR] Unsafe rail state BUCK=0x%02X LDSW=0x%02X!\n",
			       buck_stat, ldsw_stat);
			return -EIO;
		}
	}

	bool vbus = false;
	float vbat_v = 3.85f, ibat_a = 0.0f, temp_c = 25.0f;
	int32_t raw_chg = 0;

	int ret = read_npm1300_telemetry(&vbus, &vbat_v, &ibat_a, &temp_c, &raw_chg);

	if (ret != 0) {
		return ret;
	}

	struct nrf_fuel_gauge_init_parameters params =
		NRF_FUEL_GAUGE_DEFAULT_INIT_PARAMETERS_SECONDARY(
			vbat_v, -ibat_a, temp_c, &lipo_model);

	if (IS_ENABLED(CONFIG_SETTINGS) && nrf_fuel_gauge_state_size <= sizeof(fg_state_buf)) {
		ssize_t len = settings_load_one(FG_SETTINGS_KEY, fg_state_buf,
						sizeof(fg_state_buf));

		if (len == (ssize_t)nrf_fuel_gauge_state_size &&
		    nrf_fuel_gauge_state_compatible_check(fg_state_buf, (size_t)len) == 0) {
			params.state = fg_state_buf;
			params.state_size = (size_t)len;
		}
	}

	ret = nrf_fuel_gauge_init(&params, NULL);
	if (ret == -EBADF && params.state != NULL) {
		params.state = NULL;
		params.state_size = 0U;
		ret = nrf_fuel_gauge_init(&params, NULL);
	}

	if (ret == 0) {
		struct sensor_value max_i_sv;
		float max_chg_a = 0.100f;

		if (sensor_channel_get(npm_chg, SENSOR_CHAN_GAUGE_DESIRED_CHARGING_CURRENT,
				       &max_i_sv) == 0) {
			max_chg_a = (float)max_i_sv.val1 + ((float)max_i_sv.val2 * 1.0e-6f);
		}
		if (max_chg_a <= 0.005f) {
			max_chg_a = 0.100f;
		}

		union nrf_fuel_gauge_ext_state_info_data lim = {
			.charge_current_limit = max_chg_a,
		};
		union nrf_fuel_gauge_ext_state_info_data term = {
			.charge_term_current = max_chg_a * 0.10f,
		};

		(void)nrf_fuel_gauge_ext_state_update(
			NRF_FUEL_GAUGE_EXT_STATE_INFO_CHARGE_CURRENT_LIMIT, &lim);
		(void)nrf_fuel_gauge_ext_state_update(
			NRF_FUEL_GAUGE_EXT_STATE_INFO_TERM_CURRENT, &term);

		fg_ref_uptime_ms = k_uptime_get();
		fg_ready = true;
	}

	sample_and_update(true);
	(void)k_work_reschedule(&power_poll_work,
				K_MSEC(next_poll_delay_ms(latest_pwr.vbus_present)));
	return 0;
}

void power_mgr_set_power_state(enum watch_power_state state)
{
	(void)k_mutex_lock(&pwr_mutex, K_FOREVER);
	cur_pwr_state = state;
	bool vbus = latest_pwr.vbus_present;

	(void)k_mutex_unlock(&pwr_mutex);

	(void)k_work_reschedule(&power_poll_work, K_MSEC(next_poll_delay_ms(vbus)));
}

void power_mgr_notify_usb_irq(void)
{
	(void)atomic_set(&force_next_pub, 1);
	(void)k_work_reschedule(&power_poll_work, K_MSEC(15));
}

void power_mgr_request_immediate_publish(void)
{
	(void)atomic_set(&force_next_pub, 1);
	(void)k_work_reschedule(&power_poll_work, K_NO_WAIT);
}

void power_mgr_get_snapshot(struct watch_power_msg *out)
{
	if (out == NULL) {
		return;
	}
	(void)k_mutex_lock(&pwr_mutex, K_FOREVER);
	*out = latest_pwr;
	(void)k_mutex_unlock(&pwr_mutex);
}

static void persist_state_before_shutdown(bool is_real_shutdown)
{
	/*
	 * 1. Save wall-clock epoch and fuel-gauge state to internal RRAM first (< 1 ms)
	 *    so exact UTC time and battery learning are guaranteed persisted even if an
	 *    external debugger reset arrives before external LittleFS NOR erase finishes.
	 */
	time_mgr_save_now();
	if (IS_ENABLED(CONFIG_SETTINGS) && fg_ready &&
	    nrf_fuel_gauge_state_size <= sizeof(fg_state_buf)) {
		(void)k_mutex_lock(&pwr_mutex, K_FOREVER);
		if (nrf_fuel_gauge_state_get(fg_state_buf, sizeof(fg_state_buf)) == 0) {
			(void)settings_save_one(FG_SETTINGS_KEY, fg_state_buf,
						nrf_fuel_gauge_state_size);
		}
		(void)k_mutex_unlock(&pwr_mutex);
	}

	/*
	 * 2. Finalize any active sports session ONLY on real power-off/reboot (never on
	 *    non-destructive probe-rs attach checkpoints), then append partial step/env
	 *    telemetry into the RAM buffer. The caller's `flash_log_checkpoint_summary()`
	 *    or `flash_log_close_shutdown()` flushes both buffered records and the FSSH
	 *    summary in a single coalesced LittleFS commit.
	 */
	if (is_real_shutdown) {
		sports_mgr_finalize_before_shutdown();
	}
	sensor_mgr_log_partial_before_shutdown();
}

void power_mgr_checkpoint_state(void)
{
	persist_state_before_shutdown(false);
	/*
	 * Append an FSSH summary checkpoint while keeping the segment open:
	 * if probe-rs flashes/resets right after, the segment is cleanly sealed;
	 * if it only attached for RTT, logging seamlessly continues in the same file.
	 */
	(void)flash_log_checkpoint_summary("CHKPT");
}

void power_mgr_enter_ship_mode(void)
{
	printk("[PWR] Entering nPM1300 Ship Mode (Power Off)...\n");
	(void)k_work_cancel_delayable(&power_poll_work);
	feedback_mgr_stop_melody();
	feedback_mgr_backlight_off();
	persist_state_before_shutdown(true);
	(void)flash_log_close_shutdown("SHIPOFF");

	/* Clear reflective MIP panel so it goes blank instead of holding a frozen screen */
	(void)lpm013m126a_clear();
	k_msleep(20);

	if (device_is_ready(npm_regs)) {
		(void)regulator_parent_ship_mode(npm_regs);
		k_msleep(100);
		/*
		 * Note: nPM1300 hardware blocks Ship Mode while 5V VBUS is attached.
		 * If USB is still plugged in, retry every 250 ms so unplugging USB
		 * immediately completes power-off into ~370 nA Ship Mode.
		 */
		printk("[PWR] USB VBUS present — unplug USB-C to finish Ship Mode power-off.\n");
		while (1) {
			(void)regulator_parent_ship_mode(npm_regs);
			k_msleep(250);
		}
	}
}

void power_mgr_reboot(void)
{
	printk("[PWR] Saving state & cold-rebooting nRF54L15...\n");
	(void)k_work_cancel_delayable(&power_poll_work);
	feedback_mgr_stop_melody();
	feedback_mgr_backlight_off();
	persist_state_before_shutdown(true);
	(void)flash_log_close_shutdown("REBOOT");
	k_msleep(30);
	sys_reboot(SYS_REBOOT_COLD);
}
