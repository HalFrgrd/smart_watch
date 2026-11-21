/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Cycle-accurate WS2812B RGB LED Driver for SmartWatch rev13 (nRF54L15 @ 128 MHz)
 *
 * Hardware & thermal safety notes:
 *   - Supply: 3V0_PERIPH_SECONDARY from U8 (nPM1300) LDO2 in Load-Switch mode
 *     with active-discharge (2 kOhm pull-down to GND when disabled).
 *   - Data:   P2.07 (U1 Pad 21) -> R8 (100 Ohm) -> LED2 DIN -> LED2 DO -> LED1 DIN.
 *   - Cutout mounting: LED2 & LED1 sit inverted inside PCB cutouts without a copper
 *     heat-spreader behind them. All RGB values are clamped to WS2812_THERMAL_MAX_CH
 *     (20/255 -> < 2 mW single-channel, < 5 mW white).
 *   - Guaranteed shutoff: ws2812_rev13_power_off() latches (0,0,0) black into both
 *     LEDs, drives P2.07 LOW (preventing DIN ESD diode back-powering), drains
 *     Zephyr's regulator refcnt, and writes TASKLDSW2CLR (0x0803 = 1) directly so
 *     LDO2 can never remain stuck ON across MCU soft-resets.
 */

#include "ws2812_nrf54.h"

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/mfd/npm13xx.h>
#include <zephyr/drivers/regulator.h>
#include <zephyr/sys/util.h>
#include <cmsis_core.h>
#include <hal/nrf_gpio.h>

#define USER_NODE DT_PATH(zephyr_user)
BUILD_ASSERT(DT_GPIO_PIN(USER_NODE, led_data_gpios) == 7, "LED_DATA_IN must be P2.07");

#define LED_DATA_PIN_ABS NRF_GPIO_PIN_MAP(2, 7)

#define NPM_LDSW_BASE           0x08U
#define NPM_TASK_LDSW2_SET      0x02U
#define NPM_TASK_LDSW2_CLR      0x03U
#define NPM_LDSW_OFFSET_STATUS  0x04U
#define NPM_LDSW2_ON_MASK       0x0CU

/* 128 MHz CPU = 7.8125 ns per DWT cycle:
 *   T0H = ~350 ns (45 cyc), T0L = ~850 ns (109 cyc)
 *   T1H = ~750 ns (96 cyc), T1L = ~450 ns (58 cyc)
 */
#define CYC_T0H 45U
#define CYC_T0L 109U
#define CYC_T1H 96U
#define CYC_T1L 58U

static const struct device *const npm_mfd  = DEVICE_DT_GET(DT_NODELABEL(npm1300));
static const struct device *const ldo2_dev = DEVICE_DT_GET(DT_NODELABEL(npm1300_ldo2));
static const struct gpio_dt_spec led_gpio  = GPIO_DT_SPEC_GET(USER_NODE, led_data_gpios);

static ALWAYS_INLINE uint8_t clamp_thermal(uint8_t v)
{
	return MIN(v, (uint8_t)WS2812_THERMAL_MAX_CH);
}

static ALWAYS_INLINE void dwt_wait_cycles(uint32_t cycles)
{
	uint32_t start = DWT->CYCCNT;

	while ((DWT->CYCCNT - start) < cycles) {
	}
}

static void ws2812_send_byte_grb(uint8_t byte)
{
	for (int bit = 7; bit >= 0; bit--) {
		if ((byte >> bit) & 1U) {
			nrf_gpio_pin_set(LED_DATA_PIN_ABS);
			dwt_wait_cycles(CYC_T1H);
			nrf_gpio_pin_clear(LED_DATA_PIN_ABS);
			dwt_wait_cycles(CYC_T1L);
		} else {
			nrf_gpio_pin_set(LED_DATA_PIN_ABS);
			dwt_wait_cycles(CYC_T0H);
			nrf_gpio_pin_clear(LED_DATA_PIN_ABS);
			dwt_wait_cycles(CYC_T0L);
		}
	}
}

static void ws2812_shift_raw_pixels(uint8_t r0, uint8_t g0, uint8_t b0,
				    uint8_t r1, uint8_t g1, uint8_t b1)
{
	nrf_gpio_pin_clear(LED_DATA_PIN_ABS);
	k_busy_wait(100U);

	unsigned int key = irq_lock();

	/* Chain order on rev13 PCB: P2.07 -> LED2 (index 0) -> LED1 (index 1) */
	ws2812_send_byte_grb(g0);
	ws2812_send_byte_grb(r0);
	ws2812_send_byte_grb(b0);

	ws2812_send_byte_grb(g1);
	ws2812_send_byte_grb(r1);
	ws2812_send_byte_grb(b1);

	irq_unlock(key);

	/* Latch > 80 us */
	nrf_gpio_pin_clear(LED_DATA_PIN_ABS);
	k_busy_wait(120U);
}

int ws2812_rev13_init(void)
{
	CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
	DWT->CYCCNT = 0U;
	DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

	if (!gpio_is_ready_dt(&led_gpio)) {
		return -ENODEV;
	}
	int ret = gpio_pin_configure_dt(&led_gpio, GPIO_OUTPUT_INACTIVE);

	if (ret < 0) {
		return ret;
	}

	/* Ensure LEDs and LDO2 rail are strictly OFF immediately on init */
	return ws2812_rev13_power_off();
}

int ws2812_rev13_set_both(uint8_t r0, uint8_t g0, uint8_t b0,
			  uint8_t r1, uint8_t g1, uint8_t b1)
{
	if (!device_is_ready(ldo2_dev) || !device_is_ready(npm_mfd)) {
		return -ENODEV;
	}

	r0 = clamp_thermal(r0);
	g0 = clamp_thermal(g0);
	b0 = clamp_thermal(b0);
	r1 = clamp_thermal(r1);
	g1 = clamp_thermal(g1);
	b1 = clamp_thermal(b1);

	if (!ws2812_rev13_is_powered()) {
		int ret = regulator_enable(ldo2_dev);

		if (ret < 0) {
			return ret;
		}
		(void)mfd_npm13xx_reg_write(npm_mfd, NPM_LDSW_BASE, NPM_TASK_LDSW2_SET, 1U);
		k_msleep(5);
	}

	ws2812_shift_raw_pixels(r0, g0, b0, r1, g1, b1);
	return 0;
}

int ws2812_rev13_power_off(void)
{
	/* 1. Latch all-black (0,0,0) first in case rail was live or slowly discharging */
	if (gpio_is_ready_dt(&led_gpio)) {
		ws2812_shift_raw_pixels(0U, 0U, 0U, 0U, 0U, 0U);
	}

	/* 2. Keep DIN strictly LOW so LED2 cannot back-power via its ESD diode */
	nrf_gpio_pin_clear(LED_DATA_PIN_ABS);

	/* 3. Drain any Zephyr regulator refcnt AND force nPM1300 TASKLDSW2CLR directly */
	if (device_is_ready(ldo2_dev)) {
		for (int i = 0; i < 4 && regulator_is_enabled(ldo2_dev); i++) {
			(void)regulator_disable(ldo2_dev);
		}
	}
	if (device_is_ready(npm_mfd)) {
		return mfd_npm13xx_reg_write(npm_mfd, NPM_LDSW_BASE, NPM_TASK_LDSW2_CLR, 1U);
	}
	return 0;
}

bool ws2812_rev13_is_powered(void)
{
	if (!device_is_ready(npm_mfd)) {
		return false;
	}
	uint8_t status = 0U;

	if (mfd_npm13xx_reg_read(npm_mfd, NPM_LDSW_BASE, NPM_LDSW_OFFSET_STATUS, &status) != 0) {
		return false;
	}
	return (status & NPM_LDSW2_ON_MASK) != 0U;
}
