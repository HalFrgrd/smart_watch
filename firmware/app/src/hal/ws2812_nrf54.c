/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Cycle-accurate Xinglight XL-2121RGBC-WS2812B (LCSC C5349957) HAL Driver
 * for SmartWatch rev13 (nRF54L15 @ 128 MHz)
 */

#include "hal/ws2812_nrf54.h"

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

#define LED_PIN_MASK BIT(7)

#define NPM_LDSW_BASE           0x08U
#define NPM_TASK_LDSW2_SET      0x02U
#define NPM_TASK_LDSW2_CLR      0x03U
#define NPM_LDSW_OFFSET_STATUS  0x04U
#define NPM_LDSW2_ON_MASK       0x0CU

#define CYC_T0H 25U
#define CYC_T0L 122U
#define CYC_T1H 99U
#define CYC_T1L 50U

static const struct device *const npm_mfd  = DEVICE_DT_GET(DT_NODELABEL(npm1300));
static const struct device *const ldo2_dev = DEVICE_DT_GET(DT_NODELABEL(npm1300_ldo2));
static const struct gpio_dt_spec led_gpio  = GPIO_DT_SPEC_GET(USER_NODE, led_data_gpios);

static ALWAYS_INLINE uint8_t clamp_thermal(uint8_t v)
{
	return MIN(v, (uint8_t)WS2812_THERMAL_MAX_CH);
}

static ALWAYS_INLINE void cpu_delay_3cyc_loop(uint32_t loops)
{
	if (loops == 0U) {
		return;
	}
	__asm__ volatile (
		".align 2\n\t"
		"1:\n\t"
		"subs %0, %0, #1\n\t"
		"bhi 1b\n\t"
		: "+r" (loops)
		:
		: "cc"
	);
}

static ALWAYS_INLINE void ws2812_wait_cycles(uint32_t cycles, bool use_dwt)
{
	if (use_dwt) {
		uint32_t start = DWT->CYCCNT;
		uint32_t guard = cycles * 4U;

		while (((DWT->CYCCNT - start) < cycles) && (guard-- > 0U)) {
		}
		if (guard > 0U) {
			return;
		}
	}
	cpu_delay_3cyc_loop((cycles + 1U) / 3U);
}

static ALWAYS_INLINE void pin_set_fast(void)
{
	NRF_P2->OUTSET = LED_PIN_MASK;
}

static ALWAYS_INLINE void pin_clr_fast(void)
{
	NRF_P2->OUTCLR = LED_PIN_MASK;
}

static __noinline void ws2812_send_frame_grb(const uint8_t grb_bytes[6], bool use_dwt)
{
	for (int i = 0; i < 6; i++) {
		uint8_t byte = grb_bytes[i];

		for (int bit = 7; bit >= 0; bit--) {
			if ((byte >> bit) & 1U) {
				pin_set_fast();
				ws2812_wait_cycles(CYC_T1H, use_dwt);
				pin_clr_fast();
				ws2812_wait_cycles(CYC_T1L, use_dwt);
			} else {
				pin_set_fast();
				ws2812_wait_cycles(CYC_T0H, use_dwt);
				pin_clr_fast();
				ws2812_wait_cycles(CYC_T0L, use_dwt);
			}
		}
	}
}

static void ws2812_shift_raw_pixels(uint8_t r0, uint8_t g0, uint8_t b0,
				    uint8_t r1, uint8_t g1, uint8_t b1)
{
	/* Chain order on rev13 PCB: P2.07 -> LED2 (index 0, bottom) -> LED1 (index 1, top) */
	const uint8_t frame[6] = { g0, r0, b0, g1, r1, b1 };

	/* Only touch TAD->DBGPWRUPREQ if debugger is not attached (NEVER set NRF_TAD->ENABLE!) */
	bool touched_tad = false;
	uint32_t prev_dbgpwr = 0U;

	if ((CoreDebug->DHCSR & CoreDebug_DHCSR_C_DEBUGEN_Msk) == 0U) {
		prev_dbgpwr = NRF_TAD->DBGPWRUPREQ;
		NRF_TAD->DBGPWRUPREQ = TAD_DBGPWRUPREQ_ACTIVE_Msk;
		touched_tad = true;
	}
	CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
	__DSB();
	__ISB();
	DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
	__DSB();
	__ISB();

	pin_clr_fast();
	k_busy_wait(300U); /* Pre-frame RESET (> 100 us per Xinglight Page 7) */

	uint32_t c0 = DWT->CYCCNT;

	__NOP();
	__NOP();
	__NOP();
	__NOP();
	__NOP();
	__NOP();
	bool use_dwt = (DWT->CYCCNT != c0);

	uint32_t primask = __get_PRIMASK();

	__disable_irq();
	CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
	DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
	ws2812_send_frame_grb(frame, use_dwt);
	if (primask == 0U) {
		__enable_irq();
	}

	pin_clr_fast();
	k_busy_wait(300U);
	if (touched_tad) {
		NRF_TAD->DBGPWRUPREQ = prev_dbgpwr;
	}
}

int ws2812_rev13_init(void)
{
	if (!gpio_is_ready_dt(&led_gpio)) {
		return -ENODEV;
	}
	int ret = gpio_pin_configure_dt(&led_gpio, GPIO_OUTPUT_INACTIVE);

	if (ret < 0) {
		return ret;
	}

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

	bool cold_power_on = !ws2812_rev13_is_powered();

	if (cold_power_on) {
		pin_clr_fast();
		int ret = regulator_enable(ldo2_dev);

		if (ret < 0) {
			return ret;
		}
		(void)mfd_npm13xx_reg_write(npm_mfd, NPM_LDSW_BASE, NPM_TASK_LDSW2_SET, 1U);
		k_msleep(12);
	}

	ws2812_shift_raw_pixels(r0, g0, b0, r1, g1, b1);

	if (cold_power_on) {
		ws2812_shift_raw_pixels(r0, g0, b0, r1, g1, b1);
	}

	return 0;
}

int ws2812_rev13_power_off(void)
{
	if (gpio_is_ready_dt(&led_gpio)) {
		ws2812_shift_raw_pixels(0U, 0U, 0U, 0U, 0U, 0U);
	}

	pin_clr_fast();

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
