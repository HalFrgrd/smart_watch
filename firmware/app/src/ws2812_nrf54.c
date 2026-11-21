/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Cycle-accurate WS2812B RGB LED Driver for SmartWatch rev13 (nRF54L15 @ 128 MHz)
 *
 * Hardware notes:
 *   - Supply: 3V0_PERIPH_SECONDARY from U8 (nPM1300) LDO2 in Load-Switch mode.
 *   - Data:   P2.07 (U1 Pad 21) -> R8 (100 Ohm) -> LED2 DIN -> LED2 DO -> LED1 DIN.
 *   - Safety: Before disabling LDO2, P2.07 MUST be driven LOW so LED2 is never
 *     phantom-powered through its DIN ESD protection diode.
 */

#include "ws2812_nrf54.h"

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/regulator.h>
#include <cmsis_core.h>
#include <hal/nrf_gpio.h>

#define USER_NODE DT_PATH(zephyr_user)
BUILD_ASSERT(DT_GPIO_PIN(USER_NODE, led_data_gpios) == 7, "LED_DATA_IN must be P2.07");

#define LED_DATA_PIN_ABS NRF_GPIO_PIN_MAP(2, 7)

/* 128 MHz CPU = 7.8125 ns per DWT cycle:
 *   T0H = ~350 ns (45 cyc), T0L = ~850 ns (109 cyc)
 *   T1H = ~750 ns (96 cyc), T1L = ~450 ns (58 cyc)
 */
#define CYC_T0H 45U
#define CYC_T0L 109U
#define CYC_T1H 96U
#define CYC_T1L 58U

static const struct device *const ldo2_dev = DEVICE_DT_GET(DT_NODELABEL(npm1300_ldo2));
static const struct gpio_dt_spec led_gpio = GPIO_DT_SPEC_GET(USER_NODE, led_data_gpios);
static bool ldo2_enabled;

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

int ws2812_rev13_init(void)
{
	CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
	DWT->CYCCNT = 0U;
	DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

	if (!gpio_is_ready_dt(&led_gpio)) {
		return -ENODEV;
	}
	return gpio_pin_configure_dt(&led_gpio, GPIO_OUTPUT_INACTIVE);
}

int ws2812_rev13_set_both(uint8_t r0, uint8_t g0, uint8_t b0,
			  uint8_t r1, uint8_t g1, uint8_t b1)
{
	if (!device_is_ready(ldo2_dev)) {
		return -ENODEV;
	}

	if (!ldo2_enabled) {
		int ret = regulator_enable(ldo2_dev);

		if (ret < 0) {
			return ret;
		}
		ldo2_enabled = true;
		k_msleep(5);
	}

	nrf_gpio_pin_clear(LED_DATA_PIN_ABS);
	k_busy_wait(100U);

	unsigned int key = irq_lock();

	/* Chain order on rev13 PCB: P2.07 -> LED2 -> LED1 */
	ws2812_send_byte_grb(g0);
	ws2812_send_byte_grb(r0);
	ws2812_send_byte_grb(b0);

	ws2812_send_byte_grb(g1);
	ws2812_send_byte_grb(r1);
	ws2812_send_byte_grb(b1);

	irq_unlock(key);

	/* Latch > 80 us */
	k_busy_wait(100U);
	return 0;
}

int ws2812_rev13_power_off(void)
{
	/* Drive DIN strictly LOW before removing 3V0_PERIPH_SECONDARY */
	nrf_gpio_pin_clear(LED_DATA_PIN_ABS);
	k_busy_wait(100U);

	if (ldo2_enabled && device_is_ready(ldo2_dev)) {
		int ret = regulator_disable(ldo2_dev);

		ldo2_enabled = false;
		return ret;
	}
	return 0;
}
