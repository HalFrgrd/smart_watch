/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Main Digital Clock Watch Face
 */

#include "app_mgr/watch_app.h"
#include "managers/ble_mgr.h"
#include "managers/feedback_mgr.h"
#include "managers/power_mgr.h"
#include "managers/sensor_mgr.h"
#include "managers/time_mgr.h"
#include "ui/fonts.h"
#include "ui/gfx.h"
#include "ui/status_bar.h"
#include "watch_apps/weather_app.h"

#include <math.h>
#include <stdio.h>
#include <zephyr/sys/util.h>

static struct watch_time_msg wf_time;
static struct watch_ble_msg wf_ble;
static struct watch_power_msg wf_pwr;
static struct watch_sensor_msg wf_sensor;
static struct watch_weather_summary wf_weather;
static bool wf_subsec_was_active;

static void wf_on_enter(void)
{
	time_mgr_get_now(&wf_time);
	ble_mgr_get_snapshot(&wf_ble);
	power_mgr_get_snapshot(&wf_pwr);
	sensor_mgr_get_snapshot(&wf_sensor);
	weather_app_get_summary(&wf_weather);
	wf_subsec_was_active = time_mgr_is_subsec_active();
}

static void wf_on_exit(void)
{
	time_mgr_stop_subsec();
	wf_subsec_was_active = false;
}

static bool wf_on_input(const struct watch_input_msg *input)
{
	if (input != NULL &&
	    input->type == WATCH_INPUT_SHORT_PRESS &&
	    input->button == WATCH_BTN_SW1_TOP_RIGHT) {
		feedback_mgr_click();
		time_mgr_trigger_subsec_10s();
		wf_subsec_was_active = true;
		return true;
	}
	return false;
}

static bool wf_on_event(const struct watch_app_event *evt)
{
	switch (evt->kind) {
	case WATCH_EVT_TIME: {
		uint8_t prev_h = wf_time.hour;
		uint8_t prev_m = wf_time.min;
		uint8_t prev_d = wf_time.mday;
		bool subsec_now = time_mgr_is_subsec_active();
		bool subsec_redraw = subsec_now || wf_subsec_was_active;
		struct watch_weather_summary new_wt;

		weather_app_get_summary(&new_wt);
		bool weather_changed = (wf_weather.valid != new_wt.valid) ||
				       (wf_weather.temp_x10 != new_wt.temp_x10) ||
				       (wf_weather.rain_24h_pct != new_wt.rain_24h_pct);

		wf_weather = new_wt;
		wf_subsec_was_active = subsec_now;
		wf_time = evt->data->time;
		return subsec_redraw ||
		       weather_changed ||
		       evt->data->time.minute_boundary ||
		       (wf_time.hour != prev_h) ||
		       (wf_time.min != prev_m) ||
		       (wf_time.mday != prev_d);
	}
	case WATCH_EVT_BLE: {
		bool changed = (wf_ble.state != evt->data->ble.state) ||
			       (wf_ble.mode != evt->data->ble.mode);

		wf_ble = evt->data->ble;
		return changed;
	}
	case WATCH_EVT_POWER: {
		int old_soc = (int)roundf(wf_pwr.soc_pct);
		int new_soc = (int)roundf(evt->data->power.soc_pct);
		bool changed = (wf_pwr.vbus_present != evt->data->power.vbus_present) ||
			       (wf_pwr.chg_state != evt->data->power.chg_state) ||
			       (old_soc != new_soc);

		wf_pwr = evt->data->power;
		return changed;
	}
	case WATCH_EVT_SENSOR: {
		bool changed = (wf_sensor.steps != evt->data->sensor.steps);

		wf_sensor = evt->data->sensor;
		return changed;
	}
	default:
		return false;
	}
}

static void draw_col_label_1x(uint16_t col_x, uint16_t col_w, uint16_t y,
			      const char *str, uint8_t fg)
{
	uint16_t w = ui_text_width(str, 1U);
	uint16_t x = (w < col_w) ? (uint16_t)(col_x + (col_w - w) / 2U) : col_x;

	ui_draw_text(x, y, str, fg, LPM_WHITE, 1U);
}

static void draw_col_val_c2x(uint16_t col_x, uint16_t col_w, uint16_t y,
			     const char *str, uint8_t fg)
{
	uint16_t w = ui_text_width_compact2x(str);
	uint16_t x = (w < col_w) ? (uint16_t)(col_x + (col_w - w) / 2U) : col_x;

	ui_draw_text_compact2x(x, y, str, fg, LPM_WHITE);
}

static void wf_on_render(enum watch_power_state pwr_state)
{
	ARG_UNUSED(pwr_state);

	gfx_clear(LPM_WHITE);

	/* 1. Top Status Bar (`y = 0..23`): BLE Pill + USB/CHG Pill + Battery % & Icon */
	ui_draw_status_bar(&wf_ble, &wf_pwr);

	/* 2. Day of Week & Date (`y = 30..45`, bold 2x) */
	char date_buf[20];
	unsigned int mday = (unsigned int)(wf_time.mday % 100U);

	snprintf(date_buf, sizeof(date_buf), "%s %02u %s",
		 time_mgr_wday_short(wf_time.wday),
		 mday,
		 time_mgr_month_short(wf_time.month));
	ui_draw_text_centered(30U, date_buf, LPM_BLACK, LPM_WHITE, 2U);

	/* 3. Center Blocky Full-Face-2 Style 56px Digital `HH:MM` (`y = 56..111`) */
	if (time_mgr_is_subsec_active()) {
		uint8_t tenth = 0U;
		char subsec_buf[12];

		time_mgr_get_now_precise(&wf_time, &tenth);
		ui_draw_clock_hhmm(56U, wf_time.hour, wf_time.min, LPM_BLACK);
		snprintf(subsec_buf, sizeof(subsec_buf), "%02u.%u",
			 (unsigned int)(wf_time.sec % 60U),
			 (unsigned int)(tenth % 10U));
		ui_draw_text_centered(116U, subsec_buf, LPM_BLACK, LPM_WHITE, 1U);
	} else {
		ui_draw_clock_hhmm(56U, wf_time.hour, wf_time.min, LPM_BLACK);
	}

	/* 4. Bottom 3-Column Strip (`y = 128..175`, lowered by 8px): TEMP | RAIN | STEPS */
	gfx_fill_rect(6U, 128U, 164U, 2U, LPM_BLACK);

	weather_app_get_summary(&wf_weather);

	char temp_buf[12];
	char rain_buf[12];
	char step_buf[12];
	uint8_t rain_col = LPM_BLACK;

	if (wf_weather.valid) {
		int t10 = CLAMP((int)wf_weather.temp_x10, -400, 999);
		int at10 = (t10 < 0) ? -t10 : t10;
		unsigned int rain = (unsigned int)CLAMP(wf_weather.rain_24h_pct, 0U, 100U);

		if (t10 <= -100) {
			snprintf(temp_buf, sizeof(temp_buf), "-%dC", at10 / 10);
		} else if (t10 < 0) {
			snprintf(temp_buf, sizeof(temp_buf), "-%d.%dC", at10 / 10, at10 % 10);
		} else {
			snprintf(temp_buf, sizeof(temp_buf), "%d.%dC", at10 / 10, at10 % 10);
		}
		snprintf(rain_buf, sizeof(rain_buf), "%u%%", rain);
		if (rain >= 40U) {
			rain_col = LPM_BLUE;
		}
	} else {
		snprintf(temp_buf, sizeof(temp_buf), "--.-C");
		snprintf(rain_buf, sizeof(rain_buf), "--%%");
	}

	if (wf_sensor.steps >= 100000U) {
		unsigned int k = (unsigned int)(wf_sensor.steps / 1000U);

		if (k > 999U) {
			k = 999U;
		}
		snprintf(step_buf, sizeof(step_buf), "%uK", k);
	} else {
		snprintf(step_buf, sizeof(step_buf), "%u", (unsigned int)wf_sensor.steps);
	}

	/* Column bounds: Col 0 [4..60] (56px), Col 1 [62..108] (46px), Col 2 [110..172] (62px) */
	gfx_draw_vline(61U, 136U, 34U, LPM_BLACK);
	gfx_draw_vline(109U, 136U, 34U, LPM_BLACK);

	/* Row 1: Crisp 1x column labels */
	draw_col_label_1x(4U,   56U, 138U, "TEMP",  LPM_RED);
	draw_col_label_1x(62U,  46U, 138U, "RAIN",  LPM_BLUE);
	draw_col_label_1x(110U, 62U, 138U, "STEPS", LPM_BLACK);

	/* Row 2: Bold compact2x weather & step values */
	draw_col_val_c2x(4U,   56U, 152U, temp_buf, LPM_BLACK);
	draw_col_val_c2x(62U,  46U, 152U, rain_buf, rain_col);
	draw_col_val_c2x(110U, 62U, 152U, step_buf, LPM_BLACK);
}

WATCH_APP_DEFINE(app_00_watchface,
	.name = "Clock",
	.active_tick_ms = 0U, /* Strictly event-driven: 1/min on chan_time (10 Hz during 10s subsec tap) */
	.inactivity_timeout_ms = 20000U,
	.sensor_leases = WATCH_LEASE_ENV_SLOW,
	.on_enter = wf_on_enter,
	.on_exit = wf_on_exit,
	.on_event = wf_on_event,
	.on_input = wf_on_input,
	.on_render = wf_on_render,
);
