/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Screen 2 (after 3D Cube): Interactive Buzzer Tune Selector & Player
 *
 * Physical Controls (viewing watch face on B.Cu):
 *   - Top-Left    (SW_2) short press : Scroll Up   (wrap-around)
 *   - Bottom-Left (SW_3) short press : Scroll Down (wrap-around)
 *   - Top-Right   (SW_1) short press : Start / Pause selected tune
 *   - Top-Left    (SW_2) ~600ms hold : 5-second Backlight (global)
 *   - Bottom-Right(SW_4) short press : Next Screen -> Settings (stops playback on exit)
 */

#include "app_mgr/watch_app.h"
#include "managers/ble_mgr.h"
#include "managers/feedback_mgr.h"
#include "managers/power_mgr.h"
#include "ui/fonts.h"
#include "ui/gfx.h"
#include "ui/status_bar.h"

#include <zephyr/sys/util.h>

#define TUNES_VISIBLE_ROWS 5U
#define TUNES_ROW_PITCH    29U
#define TUNES_ROW_HEIGHT   27U
#define TUNES_LIST_Y0      27U

static uint8_t cursor_idx;
static uint8_t scroll_top;
static struct watch_ble_msg st_ble;
static struct watch_power_msg st_pwr;

static void sync_scroll_window(void)
{
	if (cursor_idx < scroll_top) {
		scroll_top = cursor_idx;
	} else if (cursor_idx >= (uint8_t)(scroll_top + TUNES_VISIBLE_ROWS)) {
		scroll_top = (uint8_t)(cursor_idx - TUNES_VISIBLE_ROWS + 1U);
	}
	if (scroll_top + TUNES_VISIBLE_ROWS > (uint8_t)WATCH_TUNE_COUNT) {
		scroll_top = (uint8_t)(WATCH_TUNE_COUNT - TUNES_VISIBLE_ROWS);
	}
}

static void tunes_on_enter(void)
{
	ble_mgr_get_snapshot(&st_ble);
	power_mgr_get_snapshot(&st_pwr);
	sync_scroll_window();
	power_mgr_request_immediate_publish();
}

static void tunes_on_exit(void)
{
	/* Exiting the Tune Selector screen immediately stops any playing/paused tune */
	feedback_mgr_stop_melody();
}

static bool tunes_on_event(const struct watch_app_event *evt)
{
	switch (evt->kind) {
	case WATCH_EVT_BLE:
		st_ble = evt->data->ble;
		return true;
	case WATCH_EVT_POWER:
		st_pwr = evt->data->power;
		return true;
	case WATCH_EVT_TIME:
		return true;
	default:
		return false;
	}
}

static bool tunes_on_input(const struct watch_input_msg *input)
{
	if (input->type != WATCH_INPUT_SHORT_PRESS) {
		return false;
	}

	if (input->button == WATCH_BTN_SW2_TOP_LEFT) {
		cursor_idx = (cursor_idx == 0U)
			? (uint8_t)(WATCH_TUNE_COUNT - 1U)
			: (uint8_t)(cursor_idx - 1U);
		sync_scroll_window();
		feedback_mgr_click();
		return true;
	}

	if (input->button == WATCH_BTN_SW3_BOTTOM_LEFT) {
		cursor_idx = (uint8_t)((cursor_idx + 1U) % (uint8_t)WATCH_TUNE_COUNT);
		sync_scroll_window();
		feedback_mgr_click();
		return true;
	}

	if (input->button == WATCH_BTN_SW1_TOP_RIGHT) {
		feedback_mgr_toggle_tune_play_pause((enum watch_tune_id)cursor_idx);
		return true;
	}

	return false;
}

static void draw_play_icon(uint16_t x, uint16_t y, uint8_t color)
{
	/* Crisp right-pointing 7x9 play triangle */
	for (uint16_t dy = 0U; dy < 9U; dy++) {
		uint16_t w = (dy <= 4U) ? (uint16_t)(dy * 2U + 1U)
					: (uint16_t)((8U - dy) * 2U + 1U);
		uint16_t len = (w + 1U) / 2U;

		gfx_draw_hline(x, (uint16_t)(y + dy), len, color);
	}
}

static void draw_pause_icon(uint16_t x, uint16_t y, uint8_t color)
{
	/* Crisp 7x9 double vertical pause bars */
	gfx_fill_rect(x, y, 2U, 9U, color);
	gfx_fill_rect((uint16_t)(x + 5U), y, 2U, 9U, color);
}

static void tunes_on_render(enum watch_power_state pwr_state)
{
	ARG_UNUSED(pwr_state);
	power_mgr_get_snapshot(&st_pwr);
	sync_scroll_window();

	enum watch_tune_id active_tune = WATCH_TUNE_MORNING_MOOD;
	uint8_t progress_pct = 0U;
	enum watch_tune_state tune_state =
		feedback_mgr_get_tune_state(&active_tune, &progress_pct);

	gfx_clear(LPM_WHITE);

	/* Top status bar (`y = 0..23`) */
	ui_draw_status_bar(&st_ble, &st_pwr);

	/* Left-edge vertical scrollbar */
	gfx_draw_scrollbar(2U, 28U, 144U, cursor_idx, (uint16_t)WATCH_TUNE_COUNT);

	/* 5 spacious 2x visible rows (`x = 9..173`, `y = 27..171`, 29 px pitch) */
	for (uint8_t slot = 0U; slot < TUNES_VISIBLE_ROWS; slot++) {
		uint8_t item_idx = (uint8_t)(scroll_top + slot);

		if (item_idx >= (uint8_t)WATCH_TUNE_COUNT) {
			break;
		}

		uint16_t ry = (uint16_t)(TUNES_LIST_Y0 + slot * TUNES_ROW_PITCH);
		bool sel = (item_idx == cursor_idx);
		bool is_active = (tune_state != WATCH_TUNE_STATE_STOPPED &&
				  (enum watch_tune_id)item_idx == active_tune);
		const char *title = feedback_mgr_tune_title((enum watch_tune_id)item_idx);

		if (sel) {
			gfx_fill_chamfer_box(9U, ry, 165U, TUNES_ROW_HEIGHT,
					     LPM_BLACK, LPM_BLACK);
			gfx_fill_rect(13U, (uint16_t)(ry + 6U), 3U, 15U,
				      is_active ? LPM_GREEN : LPM_YELLOW);
			ui_draw_text_compact2x(20U, (uint16_t)(ry + 7U),
					       title, LPM_WHITE, LPM_BLACK);
		} else {
			ui_draw_text_compact2x(20U, (uint16_t)(ry + 7U),
					       title, LPM_BLACK, LPM_WHITE);
			if (slot + 1U < TUNES_VISIBLE_ROWS) {
				gfx_draw_hline(12U, (uint16_t)(ry + TUNES_ROW_HEIGHT + 1U),
					       159U, LPM_BLACK);
			}
		}

		if (is_active) {
			bool playing = (tune_state == WATCH_TUNE_STATE_PLAYING);
			uint8_t pill_color = playing ? LPM_GREEN : LPM_YELLOW;
			uint16_t box_x = 152U;
			uint16_t box_w = 19U;

			gfx_fill_chamfer_box(box_x, (uint16_t)(ry + 3U), box_w, 21U,
					     pill_color, sel ? LPM_WHITE : LPM_BLACK);
			if (playing) {
				draw_play_icon((uint16_t)(box_x + 7U),
					       (uint16_t)(ry + 9U), LPM_BLACK);
			} else {
				draw_pause_icon((uint16_t)(box_x + 6U),
						(uint16_t)(ry + 9U), LPM_BLACK);
			}

			/* Thin 2px progress bar along the bottom edge of the active tune row */
			uint16_t bar_w = (uint16_t)((126U * (uint32_t)progress_pct) / 100U);

			if (bar_w > 0U) {
				gfx_fill_rect(20U, (uint16_t)(ry + 23U),
					      bar_w, 2U, pill_color);
			}
		}
	}
}

WATCH_APP_DEFINE(app_01b_tunes,
	.name = "Tunes",
	.active_tick_ms = 200U, /* 5 Hz status refresh for live play/pause & progress bar */
	.inactivity_timeout_ms = 60000U,
	.sensor_leases = WATCH_LEASE_NONE,
	.on_enter = tunes_on_enter,
	.on_exit = tunes_on_exit,
	.on_event = tunes_on_event,
	.on_input = tunes_on_input,
	.on_render = tunes_on_render,
);
