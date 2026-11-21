/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Real-Time 9-Axis (BMI270 IMU + BMM150 Magnetometer) 3D Colored Cube Mode
 * for JDI LPM013M126A (176x176 3-bit RGB MIP, Paper-White background, <= 60 FPS).
 */

#ifndef SMARTWATCH_CUBE_DEMO_H_
#define SMARTWATCH_CUBE_DEMO_H_

#include <stdint.h>
#include <zephyr/device.h>

typedef uint8_t (*cube_read_btns_fn_t)(void);

void cube_demo_run(const struct device *i2c_bus, cube_read_btns_fn_t read_btns_fn);

#endif /* SMARTWATCH_CUBE_DEMO_H_ */
