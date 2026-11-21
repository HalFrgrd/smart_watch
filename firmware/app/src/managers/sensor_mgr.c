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
#include "managers/time_mgr.h"

#include <math.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/sensor.h>

#define ENV_POLL_PERIOD_MS  60000U
#define ENV_HIST_CAPACITY   1440U /* 24 hours @ 1 sample/min (4.3 KB RAM) */

static const struct device *const sht41_dev = DEVICE_DT_GET(DT_NODELABEL(sht41));
static const struct gpio_dt_spec bmi_int_gpio =
	GPIO_DT_SPEC_GET(DT_NODELABEL(bmi270), irq_gpios);
static struct gpio_callback bmi_int_cb;

static K_MUTEX_DEFINE(sensor_mutex);
static uint8_t ref_env;
static uint8_t ref_imu_fast;
static uint8_t ref_mag_fast;
static bool hw_fast_active;
static bool hw_mag_active;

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

/* SHT41 24-hour 1-minute History Ring Buffer */
static int16_t hist_temp_x10[ENV_HIST_CAPACITY];
static uint8_t hist_rh[ENV_HIST_CAPACITY];
static uint16_t hist_head;
static uint16_t hist_count;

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
	struct watch_sensor_msg copy;

	(void)k_mutex_lock(&sensor_mutex, K_FOREVER);

	if ((st.int_status & IMU_WEAR_INT_WRIST_WAKE) != 0U) {
		bmi_log_push_locked(SENSOR_BMI_EVT_WRIST_WAKE, 0U, st.steps);
		changed = true;
	}
	if ((st.int_status & IMU_WEAR_INT_WRIST_GEST) != 0U) {
		bmi_log_push_locked(SENSOR_BMI_EVT_GESTURE, (uint8_t)st.gesture, st.steps);
		changed = true;
	}
	if ((st.int_status & IMU_WEAR_INT_STEP_ACT) != 0U || st.activity != bmi_dbg.activity) {
		bmi_dbg.activity = st.activity;
		bmi_log_push_locked(SENSOR_BMI_EVT_ACTIVITY, (uint8_t)st.activity, st.steps);
		changed = true;
	}
	if ((st.int_status & IMU_WEAR_INT_STEP_CNT) != 0U) {
		bmi_log_push_locked(SENSOR_BMI_EVT_STEPS, 0U, st.steps);
		changed = true;
	}
	if (st.steps != latest_sensor.steps) {
		latest_sensor.steps = st.steps;
		bmi_dbg.steps = st.steps;
		changed = true;
	}
	copy = latest_sensor;

	(void)k_mutex_unlock(&sensor_mutex);

	if (changed && publish_if_changed) {
		(void)zbus_chan_pub(&chan_sensor, &copy, K_MSEC(20));
	}
}

static void bmi_irq_work_fn(struct k_work *work)
{
	ARG_UNUSED(work);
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

	if (want_fast == hw_fast_active && want_mag == hw_mag_active) {
		return;
	}

	if (want_fast) {
		(void)imu_mag_ll_enter_9dof_fast(want_mag);
		hw_fast_active = true;
		hw_mag_active = want_mag;
	} else {
		(void)imu_mag_ll_enter_idle_low_power();
		hw_fast_active = false;
		hw_mag_active = false;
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

	t_x10 = CLAMP(t_x10, -400, 1250);
	rh_i  = CLAMP(rh_i, 0, 100);

	(void)k_mutex_lock(&sensor_mutex, K_FOREVER);
	latest_sensor.temp_c = t_c;
	latest_sensor.rh_pct = rh;
	latest_sensor.env_valid = true;

	hist_temp_x10[hist_head] = (int16_t)t_x10;
	hist_rh[hist_head] = (uint8_t)rh_i;
	hist_head = (uint16_t)((hist_head + 1U) % ENV_HIST_CAPACITY);
	if (hist_count < ENV_HIST_CAPACITY) {
		hist_count++;
	}

	struct watch_sensor_msg copy = latest_sensor;

	(void)k_mutex_unlock(&sensor_mutex);

	if (publish) {
		(void)zbus_chan_pub(&chan_sensor, &copy, K_MSEC(20));
	}
}

static void env_poll_work_fn(struct k_work *work)
{
	ARG_UNUSED(work);
	fetch_sht41_once(true);
	process_bmi_wearable_update(true);
	(void)k_work_reschedule(&env_poll_work, K_MSEC(ENV_POLL_PERIOD_MS));
}

int sensor_mgr_init(void)
{
	int ret = imu_mag_ll_init();

	(void)k_mutex_lock(&sensor_mutex, K_FOREVER);
	bmi_dbg.wearable_ready = imu_mag_ll_wearable_ready();
	if (bmi_dbg.wearable_ready) {
		bmi_log_push_locked(SENSOR_BMI_EVT_BOOT, 1U, 0U);
	} else {
		bmi_log_push_locked(SENSOR_BMI_EVT_BOOT, 0U, 0U);
	}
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

void sensor_mgr_acquire(uint32_t lease_mask)
{
	if (lease_mask == 0U) {
		return;
	}
	(void)k_mutex_lock(&sensor_mutex, K_FOREVER);
	if ((lease_mask & WATCH_LEASE_ENV_SLOW) != 0U && ref_env < UINT8_MAX) {
		ref_env++;
	}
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
	if (lease_mask == 0U) {
		return;
	}
	(void)k_mutex_lock(&sensor_mutex, K_FOREVER);
	if ((lease_mask & WATCH_LEASE_ENV_SLOW) != 0U && ref_env > 0U) {
		ref_env--;
	}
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

void sensor_mgr_poll_bmi_now(void)
{
	process_bmi_wearable_update(true);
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

	(void)k_mutex_lock(&sensor_mutex, K_FOREVER);

	uint16_t avail = hist_count;

	if (avail == 0U) {
		(void)k_mutex_unlock(&sensor_mutex);
		return;
	}

	uint16_t take = (avail < out->span_min) ? avail : out->span_min;
	uint16_t pts  = (take <= SENSOR_ENV_HIST_MAX_PTS) ? take : SENSOR_ENV_HIST_MAX_PTS;

	/* Oldest index in ring buffer among the last `take` samples */
	uint16_t start = (uint16_t)((hist_head + ENV_HIST_CAPACITY - take) % ENV_HIST_CAPACITY);

	float t_min = 999.0f, t_max = -999.0f;
	float h_min = 999.0f, h_max = -999.0f;

	for (uint16_t i = 0U; i < pts; i++) {
		uint16_t rel = (pts <= 1U)
				       ? 0U
				       : (uint16_t)(((uint32_t)i * (uint32_t)(take - 1U)) /
						    (uint32_t)(pts - 1U));
		uint16_t idx = (uint16_t)((start + rel) % ENV_HIST_CAPACITY);
		float tc = (float)hist_temp_x10[idx] * 0.1f;
		float rh = (float)hist_rh[idx];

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
	out->temp_min = t_min;
	out->temp_max = t_max;
	out->rh_min = h_min;
	out->rh_max = h_max;

	(void)k_mutex_unlock(&sensor_mutex);
}
