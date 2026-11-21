/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Screen 0: Main Digital Clock Face (`1/min` HH:MM Refresh on Paper-White MIP)
 */

#include "app_mgr/watch_app.h"
#include "managers/ble_mgr.h"
#include "managers/power_mgr.h"
#include "managers/sensor_mgr.h"
#include "managers/time_mgr.h"
#include "ui/fonts.h"
#include "ui/gfx.h"
#include "ui/status_bar.h"

#include <math.h>
#include <stdio.h>
#include <zephyr/sys/util.h>

static struct watch_time_msg wf_time;
static struct watch_ble_msg wf_ble;
static struct watch_power_msg wf_pwr;
static struct watch_sensor_msg wf_sensor;

static void wf_on_enter(void)
{
	time_mgr_get_now(&wf_time);
	ble_mgr_get_snapshot(&wf_ble);
	power_mgr_get_snapshot(&wf_pwr);
	sensor_mgr_get_snapshot(&wf_sensor);
}

static bool wf_on_event(const struct watch_app_event *evt)
{
	switch (evt->kind) {
	case WATCH_EVT_TIME: {
		uint8_t prev_h = wf_time.hour;
		uint8_t prev_m = wf_time.min;
		uint8_t prev_d = wf_time.mday;

		wf_time = evt->data->time;
		return evt->data->time.minute_boundary ||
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
		int old_t10 = (int)roundf(wf_sensor.temp_c * 10.0f);
		int new_t10 = (int)roundf(evt->data->sensor.temp_c * 10.0f);
		int old_rh  = (int)roundf(wf_sensor.rh_pct);
		int new_rh  = (int)roundf(evt->data->sensor.rh_pct);
		bool changed = (wf_sensor.env_valid != evt->data->sensor.env_valid) ||
			       (old_t10 != new_t10) ||
			       (old_rh != new_rh);

		wf_sensor = evt->data->sensor;
		return changed;
	}
	default:
		return false;
	}
}

static void wf_on_render(enum watch_power_state pwr_state)
{
	ARG_UNUSED(pwr_state);

	gfx_clear(LPM_WHITE);

	/* 1. Top Status Bar (`y = 0..23`): BLE Pill + USB/CHG Pill + Battery % & Icon */
	ui_draw_status_bar(&wf_ble, &wf_pwr);

	/* 2. Day of Week & Date (`y = 32..47`, bold 2x) */
	char date_buf[20];
	unsigned int mday = (unsigned int)(wf_time.mday % 100U);

	snprintf(date_buf, sizeof(date_buf), "%s %02u %s",
		 time_mgr_wday_short(wf_time.wday),
		 mday,
		 time_mgr_month_short(wf_time.month));
	ui_draw_text_centered(32U, date_buf, LPM_BLACK, LPM_WHITE, 2U);

	/* 3. Center Beveled 52px Digital `HH:MM` (`y = 56..107`) */
	ui_draw_clock_hhmm(56U, wf_time.hour, wf_time.min, LPM_BLACK);

	/* 4. Bottom Environmental & Power Strip (`y = 120..175`) */
	gfx_fill_rect(6U, 120U, 164U, 2U, LPM_BLACK);

	char env_buf[24];

	if (wf_sensor.env_valid) {
		int t10 = CLAMP((int)roundf(wf_sensor.temp_c * 10.0f), -400, 999);
		char sign = (t10 < 0) ? '-' : ' ';
		int at10 = (t10 < 0) ? -t10 : t10;
		int rh = CLAMP((int)roundf(wf_sensor.rh_pct), 0, 100);

		snprintf(env_buf, sizeof(env_buf), "%c%2d.%dC  %2d%%RH",
			 sign, (at10 / 10) % 100, at10 % 10, rh);
	} else {
		snprintf(env_buf, sizeof(env_buf), " --.-C  --%%RH");
	}
	ui_draw_text_compact2x(20U, 129U, env_buf, LPM_BLACK, LPM_WHITE);

	/* Footer row: VBAT / IBAT telemetry + bottom-right screen cycle hint */
	char pwr_buf[24];
	int mv = CLAMP((int)roundf(wf_pwr.vbat_v * 100.0f), 0, 999);
	int ima = CLAMP((int)roundf(wf_pwr.ibat_ma), -999, 999);

	if (wf_pwr.vbus_present) {
		snprintf(pwr_buf, sizeof(pwr_buf), "%d.%02dV %+dMA",
			 mv / 100, mv % 100, ima);
	} else {
		snprintf(pwr_buf, sizeof(pwr_buf), "BAT %d.%02dV",
			 mv / 100, mv % 100);
	}
	ui_draw_text(8U, 158U, pwr_buf, LPM_BLACK, LPM_WHITE, 1U);

	gfx_fill_chamfer_box(134U, 154U, 38U, 15U, LPM_CYAN, LPM_BLACK);
	ui_draw_text(140U, 158U, "NXT>", LPM_BLACK, LPM_CYAN, 1U);
}

WATCH_APP_DEFINE(app_00_watchface,
	.name = "Clock",
	.active_tick_ms = 0U, /* Strictly event-driven: 1/min on chan_time! */
	.inactivity_timeout_ms = 20000U,
	.sensor_leases = WATCH_LEASE_ENV_SLOW,
	.on_enter = wf_on_enter,
	.on_exit = NULL,
	.on_event = wf_on_event,
	.on_input = NULL,
	.on_render = wf_on_render,
);
