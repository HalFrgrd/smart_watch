/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Low-Level 9-Axis IMU + Magnetometer HAL (U5 BMI270 + U9 BMM150 on Aux I2C)
 *
 * Outputs calibrated physical units transformed directly into the copper-verified
 * SmartWatch rev13 B.Cu screen coordinate frame (LED1 = 12 o'clock, LED2 = 6 o'clock):
 *   +X_scr = Right (3 o'clock), +Y_scr = Up (12 o'clock), +Z_scr = Out of LCD glass
 */

#ifndef SMARTWATCH_HAL_IMU_MAG_LL_H_
#define SMARTWATCH_HAL_IMU_MAG_LL_H_

#include <stdbool.h>
#include <stdint.h>

struct imu_9dof_sample {
	float ax_ms2, ay_ms2, az_ms2;
	float gx_rads, gy_rads, gz_rads;
	float mx_ut, my_ut, mz_ut;
	bool mag_valid;
};

int imu_mag_ll_init(void);
bool imu_mag_ll_has_bmm150(void);

int imu_mag_ll_enter_9dof_fast(bool enable_mag);
int imu_mag_ll_enter_idle_low_power(void);

int imu_mag_ll_read_9dof_screen(struct imu_9dof_sample *out);
int imu_mag_ll_read_accel_screen(float *ax_ms2, float *ay_ms2, float *az_ms2);

#endif /* SMARTWATCH_HAL_IMU_MAG_LL_H_ */
