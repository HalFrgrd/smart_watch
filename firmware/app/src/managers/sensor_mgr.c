/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Reference-Counted Sensor Lease Hub (U5 BMI270 + U9 BMM150 + U3 SHT41)
 *
 * Power Discipline:
 *   - Default (0 high-rate leases): BMM150 is parked in ~1 uA Suspend mode and
 *     BMI270 runs in ~14 uA low-power 25 Hz Accel mode; SHT41 is read once per minute.
 *   - While `cube_3d` holds `WATCH_LEASE_IMU_60HZ | WATCH_LEASE_MAG_30HZ`:
 *     switches BMI270 to 200 Hz 6-axis + Aux and BMM150 to 30 Hz Normal mode;
 *     drops both back into ultra-low-power sleep the instant `cube_3d` exits.
 */

#include "managers/sensor_mgr.h"

#include <math.h>
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/sensor.h>

#define ENV_POLL_PERIOD_MS 60000U

static const struct device *const sht41_dev = DEVICE_DT_GET(DT_NODELABEL(sht41));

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

static void env_poll_work_fn(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(env_poll_work, env_poll_work_fn);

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

	(void)k_mutex_lock(&sensor_mutex, K_FOREVER);
	latest_sensor.temp_c = t_c;
	latest_sensor.rh_pct = rh;
	latest_sensor.env_valid = true;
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
	(void)k_work_reschedule(&env_poll_work, K_MSEC(ENV_POLL_PERIOD_MS));
}

int sensor_mgr_init(void)
{
	int ret = imu_mag_ll_init();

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
