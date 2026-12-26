/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Reference-Counted Sensor Lease Hub (U5 BMI270 + U9 BMM150 + U3 SHT41)
 *
 * Power Discipline:
 *   - Default (0 high-rate leases): BMM150 is parked in ~1 uA Suspend mode and
 *     BMI270 runs in Bosch Wearable mode (~30 uA @ 50 Hz Accel, adv_power_save=1)
 *     generating hardware INT1 (P1.05) interrupts for Step Counter, Activity
 *     Recognition, Wrist Wear Wakeup, and Wrist Gestures; SHT41 is read once/min.
 *   - While `cube_3d` holds `WATCH_LEASE_IMU_60HZ | WATCH_LEASE_MAG_30HZ`:
 *     switches BMI270 to 200 Hz 6-axis + Aux and BMM150 to 30 Hz Normal mode;
 *     drops both back into ultra-low-power sleep the instant `cube_3d` exits.
 */

#include "managers/sensor_mgr.h"
#include "managers/flash_log.h"
#include "managers/power_mgr.h"
#include "managers/time_mgr.h"

#include <math.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/settings/settings.h>
#include <zephyr/sys/printk.h>

#define ENV_POLL_PERIOD_MS  60000U
#define ENV_HIST_CAPACITY   1440U /* 24 hours @ 1 sample/min (4.3 KB RAM) */
#define STEPS_SETTINGS_KEY  "sw/steps_day"

struct persisted_daily_steps {
	uint32_t yyyymmdd;
	uint32_t steps;
};

static const struct device *const sht41_dev = DEVICE_DT_GET(DT_NODELABEL(sht41));
static const struct gpio_dt_spec bmi_int_gpio =
	GPIO_DT_SPEC_GET(DT_NODELABEL(bmi270), irq_gpios);
static struct gpio_callback bmi_int_cb;

static K_MUTEX_DEFINE(sensor_mutex);
static K_MUTEX_DEFINE(hist_mutex);
static uint8_t ref_imu_fast;
static uint8_t ref_mag_fast;
static bool hw_fast_active;
static bool hw_mag_active;
static bool night_suspended;
static bool hw_suspended;

static struct watch_sensor_msg latest_sensor = {
	.temp_c = 25.0f,
	.rh_pct = 45.0f,
	.steps = 0U,
	.env_valid = false,
};

/* BMI270 Wearable Event Ring Log (newest at index 0) */
static struct sensor_bmi_debug_state bmi_dbg = {
	.wearable_ready = false,
	.steps = 0U,
	.activity = IMU_ACT_STILL,
	.event_total = 0U,
	.log_count = 0U,
};

/* SHT41 + Battery SoC 24-hour 1-minute History Ring Buffer */
static int16_t hist_temp_x10[ENV_HIST_CAPACITY];
static uint8_t hist_rh[ENV_HIST_CAPACITY];
static uint8_t hist_soc[ENV_HIST_CAPACITY];
static uint16_t hist_head;
static uint16_t hist_count;
static uint32_t hist_total_seq;

/* Cumulative Daily Step Counter (persisted across reboots/flashes in ZMS `sw/steps_day`) */
static bool sensor_mgr_ready;
static struct persisted_daily_steps cached_persisted_steps;
static uint32_t daily_steps_date;
static uint32_t daily_steps_total;
static uint32_t last_hw_steps;
static uint32_t hw_steps_accum;
static uint32_t last_logged_steps;
static uint32_t last_saved_daily_date;
static uint32_t last_saved_daily_steps;
static int64_t last_steps_save_ms;
static int64_t last_log_uptime_ms;

static uint32_t today_yyyymmdd(void)
{
	struct watch_time_msg now;

	time_mgr_get_now(&now);
	return (uint32_t)now.year * 10000U + (uint32_t)now.month * 100U + (uint32_t)now.mday;
}

static void save_daily_steps_if_needed(bool force)
{
	if (!IS_ENABLED(CONFIG_SETTINGS) || !sensor_mgr_ready) {
		return;
	}

	int64_t now_ms = k_uptime_get();
	struct persisted_daily_steps rec;
	bool should_save = false;

	(void)k_mutex_lock(&sensor_mutex, K_FOREVER);
	bool date_diff = (daily_steps_date != last_saved_daily_date);
	bool steps_diff = (daily_steps_total != last_saved_daily_steps);

	/*
	 * Do not clobber a newer persisted calendar day's step total in ZMS while the
	 * wall clock is still UNSET (default boot date prior to BLE CTS sync).
	 */
	if (time_mgr_get_source() == WATCH_TIME_SRC_UNSET &&
	    cached_persisted_steps.yyyymmdd > daily_steps_date) {
		(void)k_mutex_unlock(&sensor_mutex);
		return;
	}

	if (force && (date_diff || steps_diff || last_saved_daily_date == 0U)) {
		should_save = true;
	} else if (date_diff) {
		should_save = true;
	} else if (steps_diff &&
		   (daily_steps_total >= (last_saved_daily_steps + 100U) ||
		    (now_ms - last_steps_save_ms) >= 900000LL)) {
		should_save = true;
	}

	rec.yyyymmdd = daily_steps_date;
	rec.steps = daily_steps_total;
	if (should_save) {
		cached_persisted_steps = rec;
		last_saved_daily_date = daily_steps_date;
		last_saved_daily_steps = daily_steps_total;
		last_steps_save_ms = now_ms;
	}
	(void)k_mutex_unlock(&sensor_mutex);

	if (should_save) {
		(void)settings_save_one(STEPS_SETTINGS_KEY, &rec, sizeof(rec));
	}
}

/* Reconciles daily step total when calendar day rolls over or clock syncs to a new date */
static bool apply_step_delta_locked(uint32_t today, uint32_t delta_steps, bool *date_changed_out)
{
	bool changed = false;

	if (today != daily_steps_date) {
		bool restored_today = (cached_persisted_steps.yyyymmdd == today);

		daily_steps_date = today;
		daily_steps_total = restored_today
					    ? (cached_persisted_steps.steps + delta_steps)
					    : delta_steps;
		changed = true;
		if (date_changed_out != NULL) {
			*date_changed_out = true;
		}
	} else if (delta_steps > 0U) {
		daily_steps_total += delta_steps;
		changed = true;
	}

	if (latest_sensor.steps != daily_steps_total) {
		latest_sensor.steps = daily_steps_total;
		changed = true;
	}
	bmi_dbg.steps = daily_steps_total;
	return changed;
}

static void env_poll_work_fn(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(env_poll_work, env_poll_work_fn);

static void bmi_irq_work_fn(struct k_work *work);
static K_WORK_DEFINE(bmi_irq_work, bmi_irq_work_fn);

static void bmi_log_push_locked(enum sensor_bmi_evt_kind kind, uint8_t detail, uint32_t steps)
{
	struct watch_time_msg now;

	time_mgr_get_now(&now);

	if (bmi_dbg.log_count > 0U) {
		uint8_t move = (bmi_dbg.log_count < SENSOR_BMI_LOG_CAP)
				       ? bmi_dbg.log_count
				       : (SENSOR_BMI_LOG_CAP - 1U);
		memmove(&bmi_dbg.log[1], &bmi_dbg.log[0],
			(size_t)move * sizeof(bmi_dbg.log[0]));
	}

	bmi_dbg.log[0].hour = now.hour;
	bmi_dbg.log[0].min = now.min;
	bmi_dbg.log[0].sec = now.sec;
	bmi_dbg.log[0].kind = (uint8_t)kind;
	bmi_dbg.log[0].detail = detail;
	bmi_dbg.log[0].steps = steps;

	if (bmi_dbg.log_count < SENSOR_BMI_LOG_CAP) {
		bmi_dbg.log_count++;
	}
	bmi_dbg.event_total++;
}

static void process_bmi_wearable_update(bool publish_if_changed)
{
	struct imu_wearable_status st;

	if (imu_mag_ll_read_wearable_status(&st) != 0) {
		return;
	}

	bool changed = false;
	bool date_changed = false;
	uint32_t today = today_yyyymmdd();
	struct watch_sensor_msg copy;

	(void)k_mutex_lock(&sensor_mutex, K_FOREVER);

	/*
	 * Strict monotonic hardware step counter guard:
	 * BMI270's 32-bit step counter never decreases while powered (only reset at boot
	 * inside imu_mag_ll_init()). If a transient read ever returns < last_hw_steps or
	 * an unphysical single-interval jump (> 500 steps), ignore it rather than resetting
	 * last_hw_steps and double-counting the accumulated hardware counter.
	 */
	uint32_t delta_steps = 0U;

	if (st.steps >= last_hw_steps) {
		uint32_t raw_delta = st.steps - last_hw_steps;

		if (raw_delta <= 500U) {
			delta_steps = raw_delta;
			last_hw_steps = st.steps;
		}
	}

	hw_steps_accum += delta_steps;
	if (apply_step_delta_locked(today, delta_steps, &date_changed)) {
		changed = true;
	}

	if ((st.int_status & IMU_WEAR_INT_WRIST_WAKE) != 0U) {
		bmi_log_push_locked(SENSOR_BMI_EVT_WRIST_WAKE, 0U, daily_steps_total);
		changed = true;
	}
	if ((st.int_status & IMU_WEAR_INT_WRIST_GEST) != 0U) {
		bmi_log_push_locked(SENSOR_BMI_EVT_GESTURE, (uint8_t)st.gesture, daily_steps_total);
		changed = true;
	}
	if ((st.int_status & IMU_WEAR_INT_STEP_ACT) != 0U || st.activity != bmi_dbg.activity) {
		bmi_dbg.activity = st.activity;
		bmi_log_push_locked(SENSOR_BMI_EVT_ACTIVITY, (uint8_t)st.activity,
				    daily_steps_total);
		changed = true;
	}
	if ((st.int_status & IMU_WEAR_INT_STEP_CNT) != 0U) {
		bmi_log_push_locked(SENSOR_BMI_EVT_STEPS, 0U, daily_steps_total);
		changed = true;
	}
	copy = latest_sensor;

	(void)k_mutex_unlock(&sensor_mutex);

	if (date_changed || delta_steps > 0U) {
		save_daily_steps_if_needed(date_changed);
	}

	if (changed && publish_if_changed) {
		(void)zbus_chan_pub(&chan_sensor, &copy, K_MSEC(20));
	}
}

static void bmi_irq_work_fn(struct k_work *work)
{
	ARG_UNUSED(work);
	(void)k_mutex_lock(&sensor_mutex, K_FOREVER);
	bool susp = night_suspended;

	(void)k_mutex_unlock(&sensor_mutex);
	if (susp) {
		return;
	}
	process_bmi_wearable_update(true);
}

static void bmi_int_isr(const struct device *port, struct gpio_callback *cb, uint32_t pins)
{
	ARG_UNUSED(port);
	ARG_UNUSED(cb);
	ARG_UNUSED(pins);
	(void)k_work_submit(&bmi_irq_work);
}

static void apply_imu_leases_locked(void)
{
	bool want_fast = (ref_imu_fast > 0U) || (ref_mag_fast > 0U);
	bool want_mag  = (ref_mag_fast > 0U);
	bool want_susp = night_suspended && !want_fast;

	if (want_fast == hw_fast_active &&
	    want_mag == hw_mag_active &&
	    want_susp == hw_suspended) {
		return;
	}

	if (want_fast) {
		(void)imu_mag_ll_enter_9dof_fast(want_mag);
		hw_fast_active = true;
		hw_mag_active = want_mag;
		hw_suspended = false;
	} else if (want_susp) {
		(void)imu_mag_ll_enter_suspend();
		hw_fast_active = false;
		hw_mag_active = false;
		hw_suspended = true;
	} else {
		(void)imu_mag_ll_enter_idle_low_power();
		hw_fast_active = false;
		hw_mag_active = false;
		hw_suspended = false;
	}
}

static void fetch_sht41_once(bool publish)
{
	if (!device_is_ready(sht41_dev)) {
		return;
	}
	if (sensor_sample_fetch(sht41_dev) != 0) {
		return;
	}

	struct sensor_value tv, hv;

	if (sensor_channel_get(sht41_dev, SENSOR_CHAN_AMBIENT_TEMP, &tv) != 0 ||
	    sensor_channel_get(sht41_dev, SENSOR_CHAN_HUMIDITY, &hv) != 0) {
		return;
	}

	float t_c = (float)tv.val1 + ((float)tv.val2 * 1.0e-6f);
	float rh  = (float)hv.val1 + ((float)hv.val2 * 1.0e-6f);

	int32_t t_x10 = (int32_t)lroundf(t_c * 10.0f);
	int32_t rh_i  = (int32_t)lroundf(rh);
	struct watch_power_msg p_snap;

	power_mgr_get_snapshot(&p_snap);
	int32_t soc_i = (int32_t)lroundf(p_snap.soc_pct);

	t_x10 = CLAMP(t_x10, -400, 1250);
	rh_i  = CLAMP(rh_i, 0, 100);
	soc_i = CLAMP(soc_i, 0, 100);

	(void)k_mutex_lock(&sensor_mutex, K_FOREVER);
	latest_sensor.temp_c = t_c;
	latest_sensor.rh_pct = rh;
	latest_sensor.env_valid = true;

	struct watch_sensor_msg copy = latest_sensor;

	(void)k_mutex_unlock(&sensor_mutex);

	(void)k_mutex_lock(&hist_mutex, K_FOREVER);
	hist_temp_x10[hist_head] = (int16_t)t_x10;
	hist_rh[hist_head] = (uint8_t)rh_i;
	hist_soc[hist_head] = (uint8_t)soc_i;
	hist_head = (uint16_t)((hist_head + 1U) % ENV_HIST_CAPACITY);
	if (hist_count < ENV_HIST_CAPACITY) {
		hist_count++;
	}
	hist_total_seq++;
	(void)k_mutex_unlock(&hist_mutex);

	if (publish) {
		(void)zbus_chan_pub(&chan_sensor, &copy, K_MSEC(20));
	}
}

static void append_sensor_flash_record(bool require_nonzero_elapsed)
{
	int64_t now_ms = k_uptime_get();
	int64_t elapsed_s = (now_ms - last_log_uptime_ms) / 1000LL;

	if (require_nonzero_elapsed && elapsed_s < 1LL) {
		return;
	}
	uint8_t dur_s = (uint8_t)CLAMP(elapsed_s, 1LL, 255LL);

	/* Append sensor record (schema v1) to 16 MB flash logger SRAM buffer */
	struct watch_sensor_msg s_snap;
	struct watch_power_msg p_snap;
	enum imu_activity act;
	uint16_t steps_delta;

	(void)k_mutex_lock(&sensor_mutex, K_FOREVER);
	s_snap = latest_sensor;
	act = bmi_dbg.activity;
	uint32_t d_steps = (hw_steps_accum >= last_logged_steps)
				   ? (hw_steps_accum - last_logged_steps)
				   : hw_steps_accum;
	steps_delta = (d_steps > UINT16_MAX) ? UINT16_MAX : (uint16_t)d_steps;
	last_logged_steps = hw_steps_accum;
	last_log_uptime_ms = now_ms;
	(void)k_mutex_unlock(&sensor_mutex);

	power_mgr_get_snapshot(&p_snap);
	uint8_t soc_pct = (uint8_t)CLAMP((int)lroundf(p_snap.soc_pct), 0, 100);
	uint16_t vbat_mv = (uint16_t)CLAMP((int)lroundf(p_snap.vbat_v * 1000.0f), 0, 65535);

	(void)flash_log_append_sensor_1min(s_snap.temp_c, s_snap.rh_pct, s_snap.env_valid,
					   steps_delta, (uint8_t)act,
					   soc_pct, vbat_mv, p_snap.vbus_present, dur_s);
}

static void env_poll_work_fn(struct k_work *work)
{
	ARG_UNUSED(work);
	fetch_sht41_once(true);

	(void)k_mutex_lock(&sensor_mutex, K_FOREVER);
	bool susp = night_suspended;

	(void)k_mutex_unlock(&sensor_mutex);
	if (!susp) {
		process_bmi_wearable_update(true);
	}
	append_sensor_flash_record(false);
	(void)k_work_reschedule(&env_poll_work, K_MSEC(ENV_POLL_PERIOD_MS));
}

void sensor_mgr_log_partial_before_shutdown(void)
{
	(void)k_mutex_lock(&sensor_mutex, K_FOREVER);
	bool susp = night_suspended;

	(void)k_mutex_unlock(&sensor_mutex);
	if (!susp) {
		process_bmi_wearable_update(false);
	}
	save_daily_steps_if_needed(true);
	append_sensor_flash_record(true);
}

void sensor_mgr_reset_daily_steps(uint32_t new_steps)
{
	uint32_t today = today_yyyymmdd();
	struct watch_sensor_msg copy;

	(void)k_mutex_lock(&sensor_mutex, K_FOREVER);
	daily_steps_date = today;
	daily_steps_total = new_steps;
	cached_persisted_steps.yyyymmdd = today;
	cached_persisted_steps.steps = new_steps;
	latest_sensor.steps = new_steps;
	bmi_dbg.steps = new_steps;
	copy = latest_sensor;
	(void)k_mutex_unlock(&sensor_mutex);

	save_daily_steps_if_needed(true);
	(void)zbus_chan_pub(&chan_sensor, &copy, K_MSEC(20));
}

void sensor_mgr_rtt_diag(void)
{
	uint32_t d_date, d_tot, l_hw, hw_acc, l_log, s_date, s_steps;

	(void)k_mutex_lock(&sensor_mutex, K_FOREVER);
	d_date  = daily_steps_date;
	d_tot   = daily_steps_total;
	l_hw    = last_hw_steps;
	hw_acc  = hw_steps_accum;
	l_log   = last_logged_steps;
	s_date  = last_saved_daily_date;
	s_steps = last_saved_daily_steps;
	(void)k_mutex_unlock(&sensor_mutex);

	imu_mag_ll_rtt_diag();
	printk("  [SensorMgr] daily=%u (date=%u) | last_hw=%u | boot_accum=%u (logged=%u) | zms=%u (%u)\n\n",
	       (unsigned int)d_tot, (unsigned int)d_date,
	       (unsigned int)l_hw, (unsigned int)hw_acc, (unsigned int)l_log,
	       (unsigned int)s_steps, (unsigned int)s_date);
}

void sensor_mgr_notify_date_changed(void)
{
	if (!sensor_mgr_ready) {
		return;
	}

	uint32_t today = today_yyyymmdd();
	bool date_changed = false;
	bool changed = false;
	struct watch_sensor_msg copy;

	(void)k_mutex_lock(&sensor_mutex, K_FOREVER);
	changed = apply_step_delta_locked(today, 0U, &date_changed);
	copy = latest_sensor;
	(void)k_mutex_unlock(&sensor_mutex);

	if (date_changed) {
		save_daily_steps_if_needed(true);
	}
	if (changed) {
		(void)zbus_chan_pub(&chan_sensor, &copy, K_MSEC(20));
	}
}

int sensor_mgr_init(void)
{
	int ret = imu_mag_ll_init();
	uint32_t today = today_yyyymmdd();
	struct persisted_daily_steps saved = { 0 };
	bool have_saved = false;
	bool restored_steps = false;

	if (IS_ENABLED(CONFIG_SETTINGS) &&
	    settings_load_one(STEPS_SETTINGS_KEY, &saved, sizeof(saved)) ==
		    (ssize_t)sizeof(saved)) {
		have_saved = true;
		if (saved.yyyymmdd == today) {
			restored_steps = true;
		}
	}

	(void)k_mutex_lock(&hist_mutex, K_FOREVER);
	hist_head = 0U;
	hist_count = 0U;
	hist_total_seq = 0U;
	(void)k_mutex_unlock(&hist_mutex);

	(void)k_mutex_lock(&sensor_mutex, K_FOREVER);

	cached_persisted_steps = have_saved ? saved : (struct persisted_daily_steps){ 0 };
	daily_steps_date = today;
	daily_steps_total = restored_steps ? saved.steps : 0U;
	last_hw_steps = 0U;
	hw_steps_accum = 0U;
	last_logged_steps = 0U;
	last_saved_daily_date = restored_steps ? saved.yyyymmdd : 0U;
	last_saved_daily_steps = daily_steps_total;
	last_steps_save_ms = k_uptime_get();
	last_log_uptime_ms = last_steps_save_ms;

	latest_sensor.steps = daily_steps_total;
	bmi_dbg.steps = daily_steps_total;
	bmi_dbg.wearable_ready = imu_mag_ll_wearable_ready();
	if (bmi_dbg.wearable_ready) {
		bmi_log_push_locked(SENSOR_BMI_EVT_BOOT, 1U, daily_steps_total);
	} else {
		bmi_log_push_locked(SENSOR_BMI_EVT_BOOT, 0U, daily_steps_total);
	}
	sensor_mgr_ready = true;
	(void)k_mutex_unlock(&sensor_mutex);

	/* Arm hardware INT1 (P1.05) rising-edge interrupt for BMI270 Wearable DSP */
	if (bmi_dbg.wearable_ready && gpio_is_ready_dt(&bmi_int_gpio)) {
		if (gpio_pin_configure_dt(&bmi_int_gpio, GPIO_INPUT | GPIO_PULL_DOWN) == 0 &&
		    gpio_pin_interrupt_configure_dt(&bmi_int_gpio, GPIO_INT_EDGE_TO_ACTIVE) == 0) {
			gpio_init_callback(&bmi_int_cb, bmi_int_isr, BIT(bmi_int_gpio.pin));
			(void)gpio_add_callback(bmi_int_gpio.port, &bmi_int_cb);
		}
	}

	fetch_sht41_once(true);
	(void)k_work_reschedule(&env_poll_work, K_MSEC(ENV_POLL_PERIOD_MS));
	return ret;
}

void sensor_mgr_on_flash_log_ready(void)
{
	int16_t live_t[16];
	uint8_t live_rh[16];
	uint8_t live_soc[16];
	uint16_t live_cnt = 0U;

	(void)k_mutex_lock(&hist_mutex, K_FOREVER);

	/* Preserve up to 16 live samples collected before /lfs finished mounting */
	if (hist_count > 0U) {
		uint16_t take = (hist_count < 16U) ? hist_count : 16U;
		uint16_t start = (uint16_t)((hist_head + ENV_HIST_CAPACITY - take) %
					    ENV_HIST_CAPACITY);

		for (uint16_t i = 0U; i < take; i++) {
			uint16_t idx = (uint16_t)((start + i) % ENV_HIST_CAPACITY);

			live_t[i] = hist_temp_x10[idx];
			live_rh[i] = hist_rh[idx];
			live_soc[i] = hist_soc[idx];
		}
		live_cnt = take;
	}

	size_t restored = flash_log_load_recent_env(hist_temp_x10, hist_rh, hist_soc,
						    ENV_HIST_CAPACITY);

	hist_head = (uint16_t)(restored % ENV_HIST_CAPACITY);
	hist_count = (uint16_t)restored;
	hist_total_seq = (uint32_t)restored;

	for (uint16_t i = 0U; i < live_cnt; i++) {
		hist_temp_x10[hist_head] = live_t[i];
		hist_rh[hist_head] = live_rh[i];
		hist_soc[hist_head] = live_soc[i];
		hist_head = (uint16_t)((hist_head + 1U) % ENV_HIST_CAPACITY);
		if (hist_count < ENV_HIST_CAPACITY) {
			hist_count++;
		}
		hist_total_seq++;
	}

	(void)k_mutex_unlock(&hist_mutex);
}

void sensor_mgr_acquire(uint32_t lease_mask)
{
	if ((lease_mask & (WATCH_LEASE_IMU_60HZ | WATCH_LEASE_MAG_30HZ)) == 0U) {
		return;
	}
	(void)k_mutex_lock(&sensor_mutex, K_FOREVER);
	if ((lease_mask & WATCH_LEASE_IMU_60HZ) != 0U && ref_imu_fast < UINT8_MAX) {
		ref_imu_fast++;
	}
	if ((lease_mask & WATCH_LEASE_MAG_30HZ) != 0U && ref_mag_fast < UINT8_MAX) {
		ref_mag_fast++;
	}
	apply_imu_leases_locked();
	(void)k_mutex_unlock(&sensor_mutex);
}

void sensor_mgr_release(uint32_t lease_mask)
{
	if ((lease_mask & (WATCH_LEASE_IMU_60HZ | WATCH_LEASE_MAG_30HZ)) == 0U) {
		return;
	}
	(void)k_mutex_lock(&sensor_mutex, K_FOREVER);
	if ((lease_mask & WATCH_LEASE_IMU_60HZ) != 0U && ref_imu_fast > 0U) {
		ref_imu_fast--;
	}
	if ((lease_mask & WATCH_LEASE_MAG_30HZ) != 0U && ref_mag_fast > 0U) {
		ref_mag_fast--;
	}
	apply_imu_leases_locked();
	(void)k_mutex_unlock(&sensor_mutex);
}

void sensor_mgr_get_snapshot(struct watch_sensor_msg *out)
{
	if (out == NULL) {
		return;
	}
	(void)k_mutex_lock(&sensor_mutex, K_FOREVER);
	*out = latest_sensor;
	(void)k_mutex_unlock(&sensor_mutex);
}

bool sensor_mgr_get_cached_temp_c(float *out_temp_c)
{
	bool valid;

	(void)k_mutex_lock(&sensor_mutex, K_FOREVER);
	valid = latest_sensor.env_valid;
	if (valid && out_temp_c != NULL) {
		*out_temp_c = latest_sensor.temp_c;
	}
	(void)k_mutex_unlock(&sensor_mutex);
	return valid;
}

int sensor_mgr_read_9dof_fast(struct imu_9dof_sample *out)
{
	return imu_mag_ll_read_9dof_screen(out);
}

static volatile bool compass_fast_poll_active;

static void compass_poll_work_fn(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(compass_poll_work, compass_poll_work_fn);

static void compass_poll_work_fn(struct k_work *work)
{
	ARG_UNUSED(work);
	if (!compass_fast_poll_active) {
		return;
	}
	(void)zbus_chan_notify(&chan_sensor, K_NO_WAIT);
	(void)k_work_reschedule(&compass_poll_work, K_MSEC(50U));
}

void sensor_mgr_set_compass_fast_poll(bool enable)
{
	if (enable == compass_fast_poll_active) {
		return;
	}
	compass_fast_poll_active = enable;
	if (enable) {
		sensor_mgr_acquire(WATCH_LEASE_IMU_60HZ | WATCH_LEASE_MAG_30HZ);
		(void)k_work_reschedule(&compass_poll_work, K_MSEC(50U));
	} else {
		(void)k_work_cancel_delayable(&compass_poll_work);
		sensor_mgr_release(WATCH_LEASE_IMU_60HZ | WATCH_LEASE_MAG_30HZ);
	}
}

void sensor_mgr_poll_bmi_now(void)
{
	(void)k_mutex_lock(&sensor_mutex, K_FOREVER);
	bool susp = night_suspended;

	(void)k_mutex_unlock(&sensor_mutex);
	if (!susp) {
		process_bmi_wearable_update(true);
	}
}

void sensor_mgr_set_night_suspend(bool suspend)
{
	if (!sensor_mgr_ready) {
		return;
	}

	(void)k_mutex_lock(&sensor_mutex, K_FOREVER);
	if (night_suspended == suspend) {
		(void)k_mutex_unlock(&sensor_mutex);
		return;
	}
	bool wearable = bmi_dbg.wearable_ready;

	(void)k_mutex_unlock(&sensor_mutex);

	if (suspend) {
		/* Flush & persist any final bedtime steps before suspending BMI270 */
		process_bmi_wearable_update(false);
		save_daily_steps_if_needed(true);

		if (wearable && gpio_is_ready_dt(&bmi_int_gpio)) {
			(void)gpio_pin_interrupt_configure_dt(&bmi_int_gpio, GPIO_INT_DISABLE);
		}
		(void)k_work_cancel(&bmi_irq_work);

		(void)k_mutex_lock(&sensor_mutex, K_FOREVER);
		night_suspended = true;
		bmi_dbg.activity = IMU_ACT_STILL;
		apply_imu_leases_locked();
		(void)k_mutex_unlock(&sensor_mutex);
		printk("[SENS] BMI270 suspended for night sleep (~3 uA)\n");
	} else {
		(void)k_mutex_lock(&sensor_mutex, K_FOREVER);
		night_suspended = false;
		apply_imu_leases_locked();
		(void)k_mutex_unlock(&sensor_mutex);

		if (wearable) {
			k_msleep(2);
			struct imu_wearable_status st;

			if (imu_mag_ll_read_wearable_status(&st) == 0) {
				(void)k_mutex_lock(&sensor_mutex, K_FOREVER);
				last_hw_steps = st.steps;
				bmi_dbg.activity = st.activity;
				(void)k_mutex_unlock(&sensor_mutex);
			}
			if (gpio_is_ready_dt(&bmi_int_gpio)) {
				(void)gpio_pin_interrupt_configure_dt(&bmi_int_gpio,
								      GPIO_INT_EDGE_TO_ACTIVE);
			}
		}
		printk("[SENS] BMI270 resumed to wearable idle mode\n");
	}
}

void sensor_mgr_get_bmi_debug(struct sensor_bmi_debug_state *out)
{
	if (out == NULL) {
		return;
	}
	(void)k_mutex_lock(&sensor_mutex, K_FOREVER);
	*out = bmi_dbg;
	(void)k_mutex_unlock(&sensor_mutex);
}

void sensor_mgr_get_env_history(uint16_t span_min, struct sensor_env_history *out)
{
	if (out == NULL) {
		return;
	}
	memset(out, 0, sizeof(*out));
	out->span_min = (span_min == 0U) ? 15U : span_min;

	(void)k_mutex_lock(&hist_mutex, K_FOREVER);

	uint16_t avail = hist_count;

	if (avail == 0U) {
		(void)k_mutex_unlock(&hist_mutex);
		return;
	}

	/*
	 * Phase-locked fixed-width buckets:
	 *   15M -> 1 min/slot (up to 16 pts = 15 intervals)
	 *   1H  -> 1 min/slot (up to 61 pts = 60 intervals)
	 *   6H  -> 6 min/slot (up to 61 pts = 60 intervals)
	 *   24H -> 24 min/slot (up to 61 pts = 60 intervals)
	 *
	 * Buckets are locked to absolute sample sequence IDs (`seq / step_min`), so historical
	 * bucket averages never change when a new sample arrives.
	 */
	uint16_t max_intervals = (out->span_min <= 15U) ? 15U : 60U;
	uint16_t step_min = (out->span_min <= 60U) ? 1U : (uint16_t)(out->span_min / 60U);
	uint16_t max_pts = (uint16_t)(max_intervals + 1U);

	uint32_t newest_seq = hist_total_seq - 1U;
	uint32_t oldest_avail_seq = hist_total_seq - (uint32_t)avail;
	uint32_t newest_bucket = newest_seq / (uint32_t)step_min;
	uint32_t oldest_avail_bucket = oldest_avail_seq / (uint32_t)step_min;
	uint32_t avail_buckets = newest_bucket - oldest_avail_bucket + 1U;
	uint16_t pts = (avail_buckets < (uint32_t)max_pts)
		? (uint16_t)avail_buckets
		: max_pts;
	uint32_t first_bucket = newest_bucket - (uint32_t)(pts - 1U);

	float t_min = 999.0f, t_max = -999.0f;
	float h_min = 999.0f, h_max = -999.0f;

	for (uint16_t i = 0U; i < pts; i++) {
		uint32_t b = first_bucket + (uint32_t)i;
		uint32_t b_seq_start = b * (uint32_t)step_min;
		uint32_t b_seq_end   = b_seq_start + (uint32_t)step_min - 1U;

		if (b_seq_start < oldest_avail_seq) {
			b_seq_start = oldest_avail_seq;
		}
		if (b_seq_end > newest_seq) {
			b_seq_end = newest_seq;
		}

		int32_t t_sum = 0;
		int32_t h_sum = 0;
		uint16_t cnt = 0U;

		for (uint32_t s = b_seq_start; s <= b_seq_end; s++) {
			uint32_t back = newest_seq - s;
			uint16_t idx = (uint16_t)((hist_head + ENV_HIST_CAPACITY - 1U -
						   (uint16_t)back) % ENV_HIST_CAPACITY);

			t_sum += (int32_t)hist_temp_x10[idx];
			h_sum += (int32_t)hist_rh[idx];
			cnt++;
		}

		float tc = (cnt > 0U) ? ((float)t_sum * 0.1f / (float)cnt) : 0.0f;
		float rh = (cnt > 0U) ? ((float)h_sum / (float)cnt) : 0.0f;

		out->temp_c[i] = tc;
		out->rh_pct[i] = rh;
		if (tc < t_min) {
			t_min = tc;
		}
		if (tc > t_max) {
			t_max = tc;
		}
		if (rh < h_min) {
			h_min = rh;
		}
		if (rh > h_max) {
			h_max = rh;
		}
	}

	out->count = pts;
	out->covered_min = (pts > 1U) ? (uint16_t)((pts - 1U) * step_min) : 0U;
	out->temp_min = t_min;
	out->temp_max = t_max;
	out->rh_min = h_min;
	out->rh_max = h_max;

	(void)k_mutex_unlock(&hist_mutex);
}

void sensor_mgr_get_batt_history(uint16_t span_min, struct sensor_batt_history *out)
{
	if (out == NULL) {
		return;
	}
	memset(out, 0, sizeof(*out));
	out->span_min = (span_min == 0U) ? 15U : span_min;

	(void)k_mutex_lock(&hist_mutex, K_FOREVER);

	uint16_t avail = hist_count;

	if (avail == 0U) {
		(void)k_mutex_unlock(&hist_mutex);
		return;
	}

	uint16_t max_intervals = (out->span_min <= 15U) ? 15U : 60U;
	uint16_t step_min = (out->span_min <= 60U) ? 1U : (uint16_t)(out->span_min / 60U);
	uint16_t max_pts = (uint16_t)(max_intervals + 1U);

	uint32_t newest_seq = hist_total_seq - 1U;
	uint32_t oldest_avail_seq = hist_total_seq - (uint32_t)avail;
	uint32_t newest_bucket = newest_seq / (uint32_t)step_min;
	uint32_t oldest_avail_bucket = oldest_avail_seq / (uint32_t)step_min;
	uint32_t avail_buckets = newest_bucket - oldest_avail_bucket + 1U;
	uint16_t pts = (avail_buckets < (uint32_t)max_pts)
		? (uint16_t)avail_buckets
		: max_pts;
	uint32_t first_bucket = newest_bucket - (uint32_t)(pts - 1U);

	float s_min = 999.0f;
	float s_max = -999.0f;
	uint16_t valid_pts = 0U;

	for (uint16_t i = 0U; i < pts; i++) {
		uint32_t b = first_bucket + (uint32_t)i;
		uint32_t b_seq_start = b * (uint32_t)step_min;
		uint32_t b_seq_end   = b_seq_start + (uint32_t)step_min - 1U;

		if (b_seq_start < oldest_avail_seq) {
			b_seq_start = oldest_avail_seq;
		}
		if (b_seq_end > newest_seq) {
			b_seq_end = newest_seq;
		}

		int32_t s_sum = 0;
		uint16_t cnt = 0U;

		for (uint32_t s = b_seq_start; s <= b_seq_end; s++) {
			uint32_t back = newest_seq - s;
			uint16_t idx = (uint16_t)((hist_head + ENV_HIST_CAPACITY - 1U -
						   (uint16_t)back) % ENV_HIST_CAPACITY);

			if (hist_soc[idx] <= 100U) {
				s_sum += (int32_t)hist_soc[idx];
				cnt++;
			}
		}

		if (cnt > 0U) {
			float sc = (float)s_sum / (float)cnt;

			out->soc_pct[valid_pts++] = sc;
			if (sc < s_min) {
				s_min = sc;
			}
			if (sc > s_max) {
				s_max = sc;
			}
		}
	}

	out->count = valid_pts;
	out->covered_min = (valid_pts > 1U) ? (uint16_t)((valid_pts - 1U) * step_min) : 0U;
	out->soc_min = (valid_pts > 0U) ? s_min : 0.0f;
	out->soc_max = (valid_pts > 0U) ? s_max : 100.0f;

	(void)k_mutex_unlock(&hist_mutex);
}
