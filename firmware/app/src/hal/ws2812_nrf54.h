/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Cycle-exact 128 MHz Cortex-M33 WS2812B HAL Driver for SmartWatch rev13
 * (LED2 -> LED1 on P2.07, switched 3V0_PERIPH_SECONDARY on nPM1300 LDO2).
 *
 * Power & thermal discipline: On rev13, LED2 & LED1 are reverse-mounted in PCB
 * cutouts with switched 3.0V power on nPM1300 LDO2. Channel values are clamped
 * to WS2812_THERMAL_MAX_CH (scaled by feedback_mgr brightness preset) and LDO2
 * is completely powered off via ws2812_rev13_power_off() whenever idle (0.00 mW).
 */

#ifndef SMARTWATCH_HAL_WS2812_NRF54_H_
#define SMARTWATCH_HAL_WS2812_NRF54_H_

#include <stdbool.h>
#include <stdint.h>

#define WS2812_THERMAL_MAX_CH 255U

int ws2812_rev13_init(void);
int ws2812_rev13_set_both(uint8_t r0, uint8_t g0, uint8_t b0,
			  uint8_t r1, uint8_t g1, uint8_t b1);
int ws2812_rev13_power_off(void);
bool ws2812_rev13_is_powered(void);

#endif /* SMARTWATCH_HAL_WS2812_NRF54_H_ */
