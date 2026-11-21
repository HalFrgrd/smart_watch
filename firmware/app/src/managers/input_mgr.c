/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Physical Pushbutton Manager (SW_1..SW_4 GPIO IRQs, Debounce, Long-Hold & Stuck Guard)
 *
 * Button Mapping (viewing watch face on B.Cu, LED1 = 12 o'clock, LED2 = 6 o'clock):
 *   - SW_1 (button1, P0.04): Top-Right
 *   - SW_2 (button2, P1.07): Top-Left    [SHPHLD via D2 — MUST ALWAYS keep GPIO_PULL_UP!]
 *   - SW_3 (button3, P0.00): Bottom-Left
 *   - SW_4 (button4, P0.01): Bottom-Right
 */

#include "managers/input_mgr.h"

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/util.h>

BUILD_ASSERT(DT_GPIO_PIN(DT_NODELABEL(button1), gpios) == 4, "SW_1 must be P0.04");
BUILD_ASSERT(DT_GPIO_PIN(DT_NODELABEL(button2), gpios) == 7, "SW_2 must be P1.07");
BUILD_ASSERT((DT_GPIO_FLAGS(DT_NODELABEL(button2), gpios) & GPIO_PULL_UP) != 0,
	     "CRITICAL: SW_2 (P1.07 / SHPHLD) MUST keep GPIO_PULL_UP enabled!");
BUILD_ASSERT(DT_GPIO_PIN(DT_NODELABEL(button3), gpios) == 0, "SW_3 must be P0.00");
BUILD_ASSERT(DT_GPIO_PIN(DT_NODELABEL(button4), gpios) == 1, "SW_4 must be P0.01");

#define DEBOUNCE_DELAY_MS    25U
#define LONG_HOLD_TIME_MS    600U
#define REPEAT_PERIOD_MS     110U
#define STUCK_POLL_PERIOD_MS 250U

static const struct gpio_dt_spec btns[WATCH_BTN_COUNT] = {
	GPIO_DT_SPEC_GET(DT_NODELABEL(button1), gpios),
	GPIO_DT_SPEC_GET(DT_NODELABEL(button2), gpios),
	GPIO_DT_SPEC_GET(DT_NODELABEL(button3), gpios),
	GPIO_DT_SPEC_GET(DT_NODELABEL(button4), gpios),
};

static struct gpio_callback btn_cb[WATCH_BTN_COUNT];
static bool debounced_pressed[WATCH_BTN_COUNT];
static bool long_fired[WATCH_BTN_COUNT];
static int64_t press_start_ms[WATCH_BTN_COUNT];
static int64_t next_repeat_ms[WATCH_BTN_COUNT];
static uint8_t stuck_high_streak[WATCH_BTN_COUNT];
static volatile uint8_t stuck_mask;

static void debounce_work_fn(struct k_work *work);
static void long_hold_work_fn(struct k_work *work);
static void stuck_recovery_work_fn(struct k_work *work);

static K_WORK_DELAYABLE_DEFINE(debounce_work, debounce_work_fn);
static K_WORK_DELAYABLE_DEFINE(long_hold_work, long_hold_work_fn);
static K_WORK_DELAYABLE_DEFINE(stuck_recovery_work, stuck_recovery_work_fn);

static void publish_btn_event(enum watch_button_id btn, enum watch_input_type type)
{
	struct watch_input_msg msg = {
		.button = btn,
		.type = type,
		.stuck_mask = stuck_mask,
	};

	(void)zbus_chan_pub(&chan_input, &msg, K_MSEC(20));
}

static void btn_gpio_isr(const struct device *port, struct gpio_callback *cb, uint32_t pins)
{
	ARG_UNUSED(port);
	ARG_UNUSED(cb);
	ARG_UNUSED(pins);

	(void)k_work_reschedule(&debounce_work, K_MSEC(DEBOUNCE_DELAY_MS));
}

static void reevaluate_long_hold_timer(int64_t now_ms)
{
	uint32_t min_rem_ms = UINT32_MAX;

	for (int i = 0; i < WATCH_BTN_COUNT; i++) {
		if ((stuck_mask & BIT(i)) != 0U || !debounced_pressed[i]) {
			continue;
		}
		int64_t target_ms = long_fired[i]
			? next_repeat_ms[i]
			: (press_start_ms[i] + (int64_t)LONG_HOLD_TIME_MS);
		uint32_t rem = (now_ms >= target_ms) ? 1U : (uint32_t)(target_ms - now_ms);

		if (rem < min_rem_ms) {
			min_rem_ms = rem;
		}
	}

	if (min_rem_ms != UINT32_MAX) {
		(void)k_work_reschedule(&long_hold_work, K_MSEC(min_rem_ms));
	} else {
		(void)k_work_cancel_delayable(&long_hold_work);
	}
}

static void debounce_work_fn(struct k_work *work)
{
	ARG_UNUSED(work);
	int64_t now_ms = k_uptime_get();

	for (int i = 0; i < WATCH_BTN_COUNT; i++) {
		if ((stuck_mask & BIT(i)) != 0U) {
			continue;
		}

		bool raw_pressed = (gpio_pin_get_dt(&btns[i]) > 0);

		if (raw_pressed && !debounced_pressed[i]) {
			debounced_pressed[i] = true;
			long_fired[i] = false;
			press_start_ms[i] = now_ms;
		} else if (!raw_pressed && debounced_pressed[i]) {
			debounced_pressed[i] = false;
			if (!long_fired[i]) {
				publish_btn_event((enum watch_button_id)i,
						  WATCH_INPUT_SHORT_PRESS);
			}
			long_fired[i] = false;
		}
	}

	reevaluate_long_hold_timer(now_ms);
}

static void long_hold_work_fn(struct k_work *work)
{
	ARG_UNUSED(work);
	int64_t now_ms = k_uptime_get();

	for (int i = 0; i < WATCH_BTN_COUNT; i++) {
		if ((stuck_mask & BIT(i)) != 0U) {
			continue;
		}

		bool raw_pressed = (gpio_pin_get_dt(&btns[i]) > 0);

		if (!raw_pressed && debounced_pressed[i]) {
			debounced_pressed[i] = false;
			if (!long_fired[i]) {
				publish_btn_event((enum watch_button_id)i,
						  WATCH_INPUT_SHORT_PRESS);
			}
			long_fired[i] = false;
			continue;
		}

		if (debounced_pressed[i] && !long_fired[i] &&
		    (now_ms - press_start_ms[i]) >= (int64_t)LONG_HOLD_TIME_MS) {
			long_fired[i] = true;
			next_repeat_ms[i] = now_ms + (int64_t)REPEAT_PERIOD_MS;
			publish_btn_event((enum watch_button_id)i, WATCH_INPUT_LONG_PRESS);
		} else if (debounced_pressed[i] && long_fired[i] &&
			   now_ms >= next_repeat_ms[i]) {
			next_repeat_ms[i] = now_ms + (int64_t)REPEAT_PERIOD_MS;
			publish_btn_event((enum watch_button_id)i, WATCH_INPUT_REPEAT);
		}
	}

	reevaluate_long_hold_timer(now_ms);
}

static void stuck_recovery_work_fn(struct k_work *work)
{
	ARG_UNUSED(work);
	if (stuck_mask == 0U) {
		return;
	}

	for (int i = 0; i < WATCH_BTN_COUNT; i++) {
		if ((stuck_mask & BIT(i)) == 0U) {
			continue;
		}

		/* Active-LOW button: gpio_pin_get_dt() == 0 means physical pin is HIGH */
		if (gpio_pin_get_dt(&btns[i]) == 0) {
			stuck_high_streak[i]++;
			if (stuck_high_streak[i] >= 3U) { /* > 500 ms continuous HIGH */
				stuck_mask &= (uint8_t)~BIT(i);
				debounced_pressed[i] = false;
				long_fired[i] = false;
				(void)gpio_pin_interrupt_configure_dt(&btns[i],
								      GPIO_INT_EDGE_BOTH);
				printk("[INPUT] SW_%d released HIGH -> unmasked & armed!\n",
				       i + 1);
			}
		} else {
			stuck_high_streak[i] = 0U;
		}
	}

	if (stuck_mask != 0U) {
		(void)k_work_reschedule(&stuck_recovery_work, K_MSEC(STUCK_POLL_PERIOD_MS));
	}
}

int input_mgr_init(void)
{
	stuck_mask = 0U;

	for (int i = 0; i < WATCH_BTN_COUNT; i++) {
		if (!gpio_is_ready_dt(&btns[i])) {
			return -ENODEV;
		}
		int ret = gpio_pin_configure_dt(&btns[i], GPIO_INPUT);

		if (ret != 0) {
			return ret;
		}
		gpio_init_callback(&btn_cb[i], btn_gpio_isr, BIT(btns[i].pin));
		(void)gpio_add_callback(btns[i].port, &btn_cb[i]);
	}

	/* Brief settle to detect any prototype button bridged LOW at boot (e.g. SW_2) */
	k_msleep(20);

	for (int i = 0; i < WATCH_BTN_COUNT; i++) {
		if (gpio_pin_get_dt(&btns[i]) > 0) {
			stuck_mask |= BIT(i);
			stuck_high_streak[i] = 0U;
			(void)gpio_pin_interrupt_configure_dt(&btns[i], GPIO_INT_DISABLE);
			printk("[INPUT][WARN] SW_%d reads LOW at boot -> auto-masked until HIGH\n",
			       i + 1);
		} else {
			(void)gpio_pin_interrupt_configure_dt(&btns[i], GPIO_INT_EDGE_BOTH);
		}
	}

	if (stuck_mask != 0U) {
		(void)k_work_reschedule(&stuck_recovery_work, K_MSEC(STUCK_POLL_PERIOD_MS));
	}
	return 0;
}

uint8_t input_mgr_get_stuck_mask(void)
{
	return stuck_mask;
}

void input_mgr_inject_event(enum watch_button_id button, enum watch_input_type type)
{
	if ((unsigned int)button < (unsigned int)WATCH_BTN_COUNT) {
		publish_btn_event(button, type);
	}
}
