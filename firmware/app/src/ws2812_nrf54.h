/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Cycle-exact 128 MHz Cortex-M33 DWT WS2812B Driver for SmartWatch rev13
 * (LED2 -> LED1 on P2.07, switched 3V0_PERIPH_SECONDARY on nPM1300 LDO2).
 */

#ifndef SMARTWATCH_WS2812_NRF54_H_
#define SMARTWATCH_WS2812_NRF54_H_

#include <stdint.h>

int ws2812_rev13_init(void);
int ws2812_rev13_set_both(uint8_t r0, uint8_t g0, uint8_t b0,
			  uint8_t r1, uint8_t g1, uint8_t b1);
int ws2812_rev13_power_off(void);

#endif /* SMARTWATCH_WS2812_NRF54_H_ */
