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

static const struct device *const npm_mfd  = DEVICE_DT_GET(DT_NODELABEL(npm1300));
static const struct device *const ldo2_dev = DEVICE_DT_GET(DT_NODELABEL(npm1300_ldo2));
static const struct gpio_dt_spec led_gpio  = GPIO_DT_SPEC_GET(USER_NODE, led_data_gpios);

static ALWAYS_INLINE uint8_t clamp_thermal(uint8_t v)
{
	return MIN(v, (uint8_t)WS2812_THERMAL_MAX_CH);
}

static ALWAYS_INLINE void pin_clr_fast(void)
{
	NRF_P2->OUTCLR = LED_PIN_MASK;
}

/*
 * Cycle-exact Cortex-M33 (128 MHz = 7.8125 ns/cycle) bit-bang transmitter
 * for Xinglight XL-2121RGBC-WS2812B (Datasheet Page 8):
 *   - Tin0h ("0" high): 26 cycles = 203.1 ns (spec: Typ 250 ns, MUST be < 300 ns)
 *   - T0L   ("0" low) : 134 cycles = 1046.9 ns (spec: Typ 1000 ns)
 *   - Tin1h ("1" high): 104 cycles = 812.5 ns (spec: Min 620 ns, Typ 850 ns, Max 1000 ns)
 *   - T1L   ("1" low) : 56 cycles  = 437.5 ns (spec: Typ 400 ns)
 *   - Bit period      : 160 cycles = 1250.0 ns (800 kHz)
 *
 * All bit-decision branches execute while P2.07 is LOW; between OUTSET and OUTCLR
 * there are only deterministic register instructions (movs + subs/bhi loop).
 * Calling with pin_mask == 0U performs a no-op ICACHE warm-up pass (writing 0 to
 * OUTSET/OUTCLR does not toggle any GPIO pin) so bit 0 (G7 of LED2, bottom LED)
 * never suffers an RRAM ICACHE line-fill stall while P2.07 is HIGH.
 */
static __noinline void ws2812_send_bytes_grb(const uint8_t *buf, uint32_t len, uint32_t pin_mask)
{
	const uint8_t *end = buf + len;
	uintptr_t port_base = (uintptr_t)NRF_P2;
	uint32_t byte_val;
	uint32_t bit_cnt;
	uint32_t delay_cnt;

	__asm__ volatile (
		".syntax unified\n\t"
		".align 4\n\t"
		"1:\n\t"
		"ldrb %[byte], [%[ptr]], #1\n\t"
		"lsls %[byte], %[byte], #24\n\t"
		"movs %[bit], #8\n\t"
		"2:\n\t"
		"lsls %[byte], %[byte], #1\n\t"
		"bcc 4f\n\t"

		/* '1' bit: T1H = 104 cyc (812.5 ns), T1L = 56 cyc (437.5 ns) */
		"str %[mask], [%[port], #4]\n\t"
		"movs %[cnt], #34\n\t"
		"3:\n\t"
		"subs %[cnt], %[cnt], #1\n\t"
		"bhi 3b\n\t"
		"str %[mask], [%[port], #8]\n\t"
		"movs %[cnt], #15\n\t"
		"5:\n\t"
		"subs %[cnt], %[cnt], #1\n\t"
		"bhi 5b\n\t"
		"b 6f\n\t"

		/* '0' bit: T0H = 26 cyc (203.1 ns < 300 ns), T0L = 134 cyc (1046.9 ns) */
		".align 2\n\t"
		"4:\n\t"
		"str %[mask], [%[port], #4]\n\t"
		"movs %[cnt], #8\n\t"
		"7:\n\t"
		"subs %[cnt], %[cnt], #1\n\t"
		"bhi 7b\n\t"
		"str %[mask], [%[port], #8]\n\t"
		"movs %[cnt], #41\n\t"
		"8:\n\t"
		"subs %[cnt], %[cnt], #1\n\t"
		"bhi 8b\n\t"

		"6:\n\t"
		"subs %[bit], %[bit], #1\n\t"
		"bne 2b\n\t"
		"cmp %[ptr], %[end]\n\t"
		"bne 1b\n\t"
		: [ptr] "+r" (buf),
		  [byte] "=&r" (byte_val),
		  [bit] "=&r" (bit_cnt),
		  [cnt] "=&r" (delay_cnt)
		: [end] "r" (end),
		  [mask] "r" (pin_mask),
		  [port] "r" (port_base)
		: "memory", "cc"
	);
}

static void ws2812_shift_raw_pixels(uint8_t r0, uint8_t g0, uint8_t b0,
				    uint8_t r1, uint8_t g1, uint8_t b1)
{
	/* Chain order on rev13 PCB: P2.07 -> LED2 (index 0, bottom) -> LED1 (index 1, top) */
	const uint8_t frame[6] = { g0, r0, b0, g1, r1, b1 };
	static const uint8_t warmup[2] = { 0xAAU, 0x55U };

	pin_clr_fast();
	k_busy_wait(300U); /* Pre-frame RESET (> 100 us per Xinglight Page 7) */

	uint32_t primask = __get_PRIMASK();

	__disable_irq();
	ws2812_send_bytes_grb(warmup, sizeof(warmup), 0U);
	ws2812_send_bytes_grb(frame, sizeof(frame), LED_PIN_MASK);
	if (primask == 0U) {
		__enable_irq();
	}

	pin_clr_fast();
	k_busy_wait(300U);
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
	/* Only shift dark pixels if LDO2 is currently powered (avoid driving 3V DIN into 0V VDD) */
	if (ws2812_rev13_is_powered() && gpio_is_ready_dt(&led_gpio)) {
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
