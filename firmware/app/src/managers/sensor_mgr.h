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

int sensor_mgr_init(void);

void sensor_mgr_acquire(uint32_t lease_mask);
void sensor_mgr_release(uint32_t lease_mask);

void sensor_mgr_get_snapshot(struct watch_sensor_msg *out);
bool sensor_mgr_get_cached_temp_c(float *out_temp_c);
int sensor_mgr_read_9dof_fast(struct imu_9dof_sample *out);

#endif /* SMARTWATCH_MANAGERS_SENSOR_MGR_H_ */
