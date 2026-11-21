/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Screen 2: Interactive Settings Screen (Event-Driven Paper-White MIP Menu)
 *
 * Physical Controls (viewing watch face on B.Cu):
 *   - Top-Left    (SW_2) short press : Scroll Up   (wrap-around)
 *   - Bottom-Left (SW_3) short press : Scroll Down (wrap-around)
 *   - Top-Right   (SW_1) short press : Toggle / Cycle selected setting's value
 *   - Top-Left    (SW_2) ~600ms hold : 5-second Backlight (global)
 *   - Bottom-Right(SW_4) short press : Next Screen -> Clock Face (global)
 */

#include "app_mgr/watch_app.h"
#include "managers/ble_mgr.h"
#include "managers/feedback_mgr.h"
#include "managers/power_mgr.h"
#include "managers/time_mgr.h"
#include "ui/fonts.h"
#include "ui/gfx.h"
#include "ui/status_bar.h"

#include <math.h>
#include <stdio.h>
#include <zephyr/sys/util.h>

enum settings_item_id {
	SET_ITEM_BLE     = 0,
	SET_ITEM_SOUND   = 1,
	SET_ITEM_LIGHT   = 2,
	SET_ITEM_HOUR    = 3,
	SET_ITEM_MIN     = 4,
	SET_ITEM_BATTERY = 5,
	SET_ITEM_COUNT   = 6,
};

static uint8_t cursor_idx;
static struct watch_ble_msg st_ble;
static struct watch_power_msg st_pwr;
static struct watch_time_msg st_time;

static void settings_refresh_snapshots(void)
{
	ble_mgr_get_snapshot(&st_ble);
	power_mgr_get_snapshot(&st_pwr);
	time_mgr_get_now(&st_time);
}

static void settings_on_enter(void)
{
	settings_refresh_snapshots();
	power_mgr_request_immediate_publish();
}

static bool settings_on_event(const struct watch_app_event *evt)
{
	switch (evt->kind) {
	case WATCH_EVT_BLE:
		st_ble = evt->data->ble;
		return true;
	case WATCH_EVT_POWER:
		st_pwr = evt->data->power;
		return true;
	case WATCH_EVT_TIME:
		st_time = evt->data->time;
		return true;
	default:
		return false;
	}
}

static void activate_selected_item(void)
{
	switch ((enum settings_item_id)cursor_idx) {
	case SET_ITEM_BLE:
		feedback_mgr_click();
		ble_mgr_cycle_mode();
		ble_mgr_get_snapshot(&st_ble);
		break;
	case SET_ITEM_SOUND:
		feedback_mgr_toggle_sound();
		break;
	case SET_ITEM_LIGHT:
		feedback_mgr_click();
		feedback_mgr_cycle_light_level();
		break;
	case SET_ITEM_HOUR:
		feedback_mgr_click();
		time_mgr_step_hour(1);
		time_mgr_get_now(&st_time);
		break;
	case SET_ITEM_MIN:
		feedback_mgr_click();
		time_mgr_step_minute(1);
		time_mgr_get_now(&st_time);
		break;
	case SET_ITEM_BATTERY:
	default:
		feedback_mgr_click();
		power_mgr_request_immediate_publish();
		power_mgr_get_snapshot(&st_pwr);
		break;
	}
}

static bool settings_on_input(const struct watch_input_msg *input)
{
	if (input->type != WATCH_INPUT_SHORT_PRESS) {
		return false;
	}

	if (input->button == WATCH_BTN_SW2_TOP_LEFT) {
		/* Scroll UP (with wrap-around) */
		feedback_mgr_click();
		cursor_idx = (cursor_idx == 0U)
			? (uint8_t)(SET_ITEM_COUNT - 1U)
			: (uint8_t)(cursor_idx - 1U);
		return true;
	}

	if (input->button == WATCH_BTN_SW3_BOTTOM_LEFT) {
		/* Scroll DOWN (with wrap-around) */
		feedback_mgr_click();
		cursor_idx = (uint8_t)((cursor_idx + 1U) % (uint8_t)SET_ITEM_COUNT);
		return true;
	}

	if (input->button == WATCH_BTN_SW1_TOP_RIGHT) {
		/* Toggle or cycle selected setting value */
		activate_selected_item();
		return true;
	}

	return false;
}

static void format_row_strings(enum settings_item_id id,
			       char *label_out, size_t label_cap,
			       char *val_out, size_t val_cap,
			       uint8_t *badge_color_out)
{
	*badge_color_out = LPM_WHITE;

	switch (id) {
	case SET_ITEM_BLE:
		snprintf(label_out, label_cap, "BLUETOOTH");
		snprintf(val_out, val_cap, "%s/%s",
			 ble_mgr_mode_str(st_ble.mode),
			 ble_mgr_state_short_str(st_ble.state));
		if (st_ble.state == WATCH_BLE_STATE_CONNECTED) {
			*badge_color_out = LPM_GREEN;
		} else if (st_ble.state == WATCH_BLE_STATE_ADVERTISING) {
			*badge_color_out = LPM_YELLOW;
		} else if (st_ble.state == WATCH_BLE_STATE_ON) {
			*badge_color_out = LPM_CYAN;
		}
		break;

	case SET_ITEM_SOUND: {
		bool snd = feedback_mgr_get_sound_enabled();

		snprintf(label_out, label_cap, "SOUND");
		snprintf(val_out, val_cap, "%s", snd ? "ON" : "OFF");
		*badge_color_out = snd ? LPM_GREEN : LPM_WHITE;
		break;
	}

	case SET_ITEM_LIGHT: {
		enum watch_light_level lvl = feedback_mgr_get_light_level();

		snprintf(label_out, label_cap, "LIGHT 5S");
		snprintf(val_out, val_cap, "%s", feedback_mgr_light_level_str(lvl));
		*badge_color_out = LPM_CYAN;
		break;
	}

	case SET_ITEM_HOUR:
		snprintf(label_out, label_cap, "SET HOUR");
		snprintf(val_out, val_cap, "%02u H", (unsigned int)(st_time.hour % 24U));
		*badge_color_out = LPM_YELLOW;
		break;

	case SET_ITEM_MIN:
		snprintf(label_out, label_cap, "SET MIN");
		snprintf(val_out, val_cap, ":%02u M", (unsigned int)(st_time.min % 60U));
		*badge_color_out = LPM_YELLOW;
		break;

	case SET_ITEM_BATTERY:
	default: {
		int mv = CLAMP((int)roundf(st_pwr.vbat_v * 100.0f), 0, 999);
		int ima = CLAMP((int)roundf(st_pwr.ibat_ma), -999, 999);
		int soh = CLAMP((int)roundf(st_pwr.soh_pct), 0, 100);

		snprintf(label_out, label_cap, "SOH %3d%%", soh);
		snprintf(val_out, val_cap, "%d.%02dV%+dMA",
			 mv / 100, mv % 100, ima);
		*badge_color_out = st_pwr.vbus_present ? LPM_CYAN : LPM_GREEN;
		break;
	}
	}
}

static void settings_on_render(enum watch_power_state pwr_state)
{
	ARG_UNUSED(pwr_state);
	power_mgr_get_snapshot(&st_pwr);

	gfx_clear(LPM_WHITE);

	/* Top status bar (`y = 0..23`) */
	ui_draw_status_bar(&st_ble, &st_pwr);

	/* 6 crisp menu rows (`y = 26..157`, 22 px pitch) */
	for (uint8_t i = 0U; i < (uint8_t)SET_ITEM_COUNT; i++) {
		uint16_t ry = (uint16_t)(26U + i * 22U);
		bool sel = (i == cursor_idx);

		char label[16];
		char val[16];
		uint8_t pill_color = LPM_WHITE;

		format_row_strings((enum settings_item_id)i,
				   label, sizeof(label),
				   val, sizeof(val),
				   &pill_color);

		if (sel) {
			/* High-contrast black selection bar with white text + colored value pill */
			gfx_fill_chamfer_box(3U, ry, 170U, 20U, LPM_BLACK, LPM_BLACK);
			ui_draw_text(8U, (uint16_t)(ry + 6U), ">", LPM_YELLOW, LPM_BLACK, 1U);
			ui_draw_text(17U, (uint16_t)(ry + 6U), label, LPM_WHITE, LPM_BLACK, 1U);
		} else {
			ui_draw_text(17U, (uint16_t)(ry + 6U), label, LPM_BLACK, LPM_WHITE, 1U);
			gfx_draw_hline(8U, (uint16_t)(ry + 20U), 160U, LPM_BLACK);
		}

		uint16_t vw = ui_text_width(val, 1U);
		uint16_t box_w = (uint16_t)(vw + 10U);
		uint16_t box_x = (uint16_t)(169U - box_w);

		gfx_fill_chamfer_box(box_x, (uint16_t)(ry + 2U), box_w, 16U,
				     pill_color, sel ? LPM_WHITE : LPM_BLACK);
		ui_draw_text((uint16_t)(box_x + 5U), (uint16_t)(ry + 6U),
			     val, LPM_BLACK, pill_color, 1U);
	}

	/* Self-documenting footer (`y = 161..175`) */
	gfx_fill_rect(0U, 161U, LPM_WIDTH, 15U, LPM_BLACK);
	ui_draw_text_centered(165U, "L:SCRL  TR:SET  BR:NXT", LPM_WHITE, LPM_BLACK, 1U);
}

WATCH_APP_DEFINE(app_02_settings,
	.name = "Settings",
	.active_tick_ms = 0U, /* 0 Hz idle redraw — updates strictly on button/status event */
	.inactivity_timeout_ms = 30000U,
	.sensor_leases = WATCH_LEASE_NONE,
	.on_enter = settings_on_enter,
	.on_exit = NULL,
	.on_event = settings_on_event,
	.on_input = settings_on_input,
	.on_render = settings_on_render,
);
