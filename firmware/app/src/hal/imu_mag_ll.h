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

/* BMI270 Wearable Mode INT_STATUS_0 (0x1C) bitmasks */
#define IMU_WEAR_INT_STEP_CNT   0x02U
#define IMU_WEAR_INT_STEP_ACT   0x04U
#define IMU_WEAR_INT_WRIST_WAKE 0x08U
#define IMU_WEAR_INT_WRIST_GEST 0x10U

enum imu_activity {
	IMU_ACT_STILL   = 0,
	IMU_ACT_WALK    = 1,
	IMU_ACT_RUN     = 2,
	IMU_ACT_UNKNOWN = 3,
};

enum imu_wrist_gesture {
	IMU_GEST_UNKNOWN   = 0,
	IMU_GEST_PUSH_DOWN = 1,
	IMU_GEST_PIVOT_UP  = 2,
	IMU_GEST_SHAKE     = 3,
	IMU_GEST_FLICK_IN  = 4,
	IMU_GEST_FLICK_OUT = 5,
};

struct imu_wearable_status {
	uint8_t int_status;
	uint32_t steps;
	enum imu_activity activity;
	enum imu_wrist_gesture gesture;
};

int imu_mag_ll_init(void);
bool imu_mag_ll_has_bmm150(void);
bool imu_mag_ll_wearable_ready(void);

int imu_mag_ll_enter_9dof_fast(bool enable_mag);
int imu_mag_ll_enter_idle_low_power(void);

int imu_mag_ll_read_9dof_screen(struct imu_9dof_sample *out);
int imu_mag_ll_read_accel_screen(float *ax_ms2, float *ay_ms2, float *az_ms2);
int imu_mag_ll_read_wearable_status(struct imu_wearable_status *out);
void imu_mag_ll_rtt_diag(void);

#endif /* SMARTWATCH_HAL_IMU_MAG_LL_H_ */
