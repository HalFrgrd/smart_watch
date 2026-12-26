/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Reference-Counted Sensor Lease Hub (U5 BMI270 + U9 BMM150 + U3 SHT41)
 */

#ifndef SMARTWATCH_MANAGERS_SENSOR_MGR_H_
#define SMARTWATCH_MANAGERS_SENSOR_MGR_H_

#include <stdbool.h>
#include <stdint.h>
#include <zephyr/sys/util.h>
#include "events/watch_events.h"
#include "hal/imu_mag_ll.h"

enum watch_sensor_lease {
	WATCH_LEASE_NONE      = 0U,
	WATCH_LEASE_ENV_SLOW  = BIT(0), /* SHT41 1/min ambient temp & RH */
	WATCH_LEASE_IMU_60HZ  = BIT(1), /* BMI270 200 Hz high-performance Accel + Gyro */
	WATCH_LEASE_MAG_30HZ  = BIT(2), /* BMM150 30 Hz Normal Continuous mode */
};

#define SENSOR_BMI_LOG_CAP      16U
#define SENSOR_ENV_HIST_MAX_PTS 72U

enum sensor_bmi_evt_kind {
	SENSOR_BMI_EVT_BOOT = 0,
	SENSOR_BMI_EVT_WRIST_WAKE,
	SENSOR_BMI_EVT_GESTURE,
	SENSOR_BMI_EVT_ACTIVITY,
	SENSOR_BMI_EVT_STEPS,
};

struct sensor_bmi_log_entry {
	uint8_t hour;
	uint8_t min;
	uint8_t sec;
	uint8_t kind;   /* enum sensor_bmi_evt_kind */
	uint8_t detail; /* enum imu_wrist_gesture or enum imu_activity */
	uint32_t steps;
};

struct sensor_bmi_debug_state {
	bool wearable_ready;
	uint32_t steps;
	enum imu_activity activity;
	uint32_t event_total;
	uint8_t log_count; /* 0..SENSOR_BMI_LOG_CAP, index 0 = newest */
	struct sensor_bmi_log_entry log[SENSOR_BMI_LOG_CAP];
};

struct sensor_env_history {
	uint16_t count;       /* 0..SENSOR_ENV_HIST_MAX_PTS, oldest [0] .. newest [count-1] */
	uint16_t span_min;    /* Requested X-axis window in minutes (15, 60, 360, 1440) */
	uint16_t covered_min; /* Actual minutes spanned by [0..count-1] (0..span_min) */
	float temp_c[SENSOR_ENV_HIST_MAX_PTS];
	float rh_pct[SENSOR_ENV_HIST_MAX_PTS];
	float temp_min;
	float temp_max;
	float rh_min;
	float rh_max;
};

struct sensor_batt_history {
	uint16_t count;       /* 0..SENSOR_ENV_HIST_MAX_PTS, oldest [0] .. newest [count-1] */
	uint16_t span_min;    /* Requested X-axis window in minutes (15, 60, 360, 1440) */
	uint16_t covered_min; /* Actual minutes spanned by [0..count-1] (0..span_min) */
	float soc_pct[SENSOR_ENV_HIST_MAX_PTS];
	float soc_min;
	float soc_max;
};

int sensor_mgr_init(void);
void sensor_mgr_on_flash_log_ready(void);

void sensor_mgr_acquire(uint32_t lease_mask);
void sensor_mgr_release(uint32_t lease_mask);

void sensor_mgr_get_snapshot(struct watch_sensor_msg *out);
bool sensor_mgr_get_cached_temp_c(float *out_temp_c);
int sensor_mgr_read_9dof_fast(struct imu_9dof_sample *out);
void sensor_mgr_set_compass_fast_poll(bool enable);

void sensor_mgr_poll_bmi_now(void);
void sensor_mgr_set_night_suspend(bool suspend);
void sensor_mgr_notify_date_changed(void);
void sensor_mgr_log_partial_before_shutdown(void);
void sensor_mgr_get_bmi_debug(struct sensor_bmi_debug_state *out);
void sensor_mgr_get_env_history(uint16_t span_min, struct sensor_env_history *out);
void sensor_mgr_get_batt_history(uint16_t span_min, struct sensor_batt_history *out);
void sensor_mgr_reset_daily_steps(uint32_t new_steps);
void sensor_mgr_rtt_diag(void);

#endif /* SMARTWATCH_MANAGERS_SENSOR_MGR_H_ */
