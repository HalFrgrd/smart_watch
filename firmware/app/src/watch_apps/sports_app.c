/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Sports Activity Screen (Immediately after 3D Cube)
 *
 * Displays:
 *   - Top Status Bar (with BPM-flashing heart icon when HR sensor connected)
 *   - Big Heart Rate (40 px blocky numerals + BPM)
 *   - Big Active Activity Duration (MM:SS or H:MM:SS, pauses when paused)
 *   - Time of Day (HH:MM) & HR Sensor Battery %
 *
 * Controls:
 *   - SW_1 (Top-Right) short : Start / Pause / Continue (on dashboard), or Confirm popup item
 *   - SW_1 (Top-Right) hold  : Pause (if running) & open PAUSED menu (CLOSE / SAVE / DISCARD)
 *   - SW_2 (Top-Left)        : Move up in popups (Hold 600ms -> global 5s backlight)
 *   - SW_3 (Bottom-Left)     : Move down in popups
 *   - SW_4 (Bottom-Right)    : Closes active popup (DISCARD? -> PAUSED menu -> dashboard);
 *                              otherwise cycles to next screen
 */

#include "app_mgr/watch_app.h"
#include "watch_apps/sports_app.h"
#include "hal/lpm013m126a.h"
#include "managers/ble_mgr.h"
#include "managers/feedback_mgr.h"
#include "managers/hr_mgr.h"
#include "managers/power_mgr.h"
#include "managers/sports_mgr.h"
#include "managers/time_mgr.h"
#include "ui/fonts.h"
#include "ui/gfx.h"
#include "ui/status_bar.h"

#include <stdio.h>
#include <zephyr/sys/util.h>

enum sports_overlay_mode {
	SPORTS_OVERLAY_NONE    = 0,
	SPORTS_OVERLAY_PAUSE   = 1,
	SPORTS_OVERLAY_DISCARD = 2,
};

enum sports_pause_option {
	PAUSE_OPT_CLOSE   = 0,
	PAUSE_OPT_SAVE    = 1,
	PAUSE_OPT_DISCARD = 2,
	PAUSE_OPT_COUNT   = 3,
};

static struct watch_ble_msg sp_ble;
static struct watch_power_msg sp_pwr;
static struct watch_time_msg sp_time;
static struct watch_hr_msg sp_hr;
static enum sports_overlay_mode overlay_mode = SPORTS_OVERLAY_NONE;
static uint8_t pause_cursor;
static bool discard_yes;

bool sports_app_needs_1hz_tick(void)
{
	return (sports_mgr_get_state() == SPORTS_SESSION_RUNNING);
}

static void sports_refresh_snapshots(void)
{
	ble_mgr_get_snapshot(&sp_ble);
	power_mgr_get_snapshot(&sp_pwr);
	time_mgr_get_now(&sp_time);
	hr_mgr_get_snapshot(&sp_hr);
}

static void sports_on_enter(void)
{
	sports_refresh_snapshots();
	/* Always land on the clean dashboard (even when paused -> shows CONT pill) */
	overlay_mode = SPORTS_OVERLAY_NONE;
	power_mgr_request_immediate_publish();
}

static void sports_on_exit(void)
{
	overlay_mode = SPORTS_OVERLAY_NONE;
}

static bool sports_on_event(const struct watch_app_event *evt)
{
	switch (evt->kind) {
	case WATCH_EVT_BLE:
		sp_ble = evt->data->ble;
		return true;
	case WATCH_EVT_POWER:
		sp_pwr = evt->data->power;
		return true;
	case WATCH_EVT_TIME:
		sp_time = evt->data->time;
		return true;
	case WATCH_EVT_HR:
		sp_hr = evt->data->hr;
		return true;
	default:
		return false;
	}
}

static bool sports_on_input(const struct watch_input_msg *input)
{
	if (input == NULL) {
		return false;
	}

	/* Long-hold SW_1 (Top-Right, 600 ms): pause if running & open PAUSED menu */
	if (input->type == WATCH_INPUT_LONG_PRESS) {
		if (input->button == WATCH_BTN_SW1_TOP_RIGHT &&
		    overlay_mode == SPORTS_OVERLAY_NONE) {
			enum sports_session_state st = sports_mgr_get_state();

			if (st == SPORTS_SESSION_RUNNING) {
				sports_mgr_pause();
				pause_cursor = (uint8_t)PAUSE_OPT_CLOSE;
				overlay_mode = SPORTS_OVERLAY_PAUSE;
				feedback_mgr_click();
				return true;
			}
			if (st == SPORTS_SESSION_PAUSED) {
				pause_cursor = (uint8_t)PAUSE_OPT_CLOSE;
				overlay_mode = SPORTS_OVERLAY_PAUSE;
				feedback_mgr_click();
				return true;
			}
		}
		return false; /* Preserve global SW_2 long-hold 5s backlight */
	}

	if (input->type != WATCH_INPUT_SHORT_PRESS) {
		return false; /* Ignore REPEAT so holding SW_1 never double-triggers */
	}

	/* 1. Discard Confirmation Popup (`YES` / `NO`) */
	if (overlay_mode == SPORTS_OVERLAY_DISCARD) {
		if (input->button == WATCH_BTN_SW2_TOP_LEFT ||
		    input->button == WATCH_BTN_SW3_BOTTOM_LEFT) {
			feedback_mgr_click();
			discard_yes = !discard_yes;
			return true;
		}
		if (input->button == WATCH_BTN_SW1_TOP_RIGHT) {
			if (discard_yes) {
				sports_mgr_end_discard();
				overlay_mode = SPORTS_OVERLAY_NONE;
				feedback_mgr_click();
			} else {
				overlay_mode = SPORTS_OVERLAY_PAUSE;
				feedback_mgr_click();
			}
			return true;
		}
		if (input->button == WATCH_BTN_SW4_BOTTOM_RIGHT) {
			/* Bottom-right on discard confirmation closes back to PAUSED menu */
			feedback_mgr_click();
			overlay_mode = SPORTS_OVERLAY_PAUSE;
			return true;
		}
		return true;
	}

	/* 2. Pause Menu Popup (`CLOSE` / `SAVE` / `DISCARD`) */
	if (overlay_mode == SPORTS_OVERLAY_PAUSE) {
		if (input->button == WATCH_BTN_SW2_TOP_LEFT) {
			feedback_mgr_click();
			pause_cursor = (pause_cursor == 0U)
				? (uint8_t)(PAUSE_OPT_COUNT - 1U)
				: (uint8_t)(pause_cursor - 1U);
			return true;
		}
		if (input->button == WATCH_BTN_SW3_BOTTOM_LEFT) {
			feedback_mgr_click();
			pause_cursor = (uint8_t)((pause_cursor + 1U) % (uint8_t)PAUSE_OPT_COUNT);
			return true;
		}
		if (input->button == WATCH_BTN_SW1_TOP_RIGHT) {
			switch ((enum sports_pause_option)pause_cursor) {
			case PAUSE_OPT_CLOSE:
				/* Just close popup (session stays paused; press SW_1 CONT to resume) */
				overlay_mode = SPORTS_OVERLAY_NONE;
				feedback_mgr_click();
				break;
			case PAUSE_OPT_SAVE:
				sports_mgr_end_save();
				overlay_mode = SPORTS_OVERLAY_NONE;
				feedback_mgr_chirp();
				break;
			case PAUSE_OPT_DISCARD:
			default:
				discard_yes = false; /* Default to NO for safety */
				overlay_mode = SPORTS_OVERLAY_DISCARD;
				feedback_mgr_click();
				break;
			}
			return true;
		}
		if (input->button == WATCH_BTN_SW4_BOTTOM_RIGHT) {
			/* Bottom-right closes the PAUSED popup back to the paused dashboard */
			feedback_mgr_click();
			overlay_mode = SPORTS_OVERLAY_NONE;
			return true;
		}
		return true;
	}

	/* 3. Main Sports Dashboard */
	if (input->button == WATCH_BTN_SW1_TOP_RIGHT) {
		enum sports_session_state st = sports_mgr_get_state();

		if (st == SPORTS_SESSION_IDLE) {
			sports_mgr_start();
			feedback_mgr_chirp();
		} else if (st == SPORTS_SESSION_RUNNING) {
			sports_mgr_pause();
			feedback_mgr_click();
		} else {
			sports_mgr_resume();
			feedback_mgr_chirp();
		}
		return true;
	}

	return false;
}

static void draw_sports_heart_icon(uint16_t x, uint16_t y, bool solid)
{
	static const char heart_solid[10][12] = {
		".KKK...KKK.",
		"KRRRK.KRRRK",
		"KRRRRKRRRRK",
		"KRRRRRRRRRK",
		"KRRRRRRRRRK",
		".KRRRRRRRK.",
		"..KRRRRRK..",
		"...KRRRK...",
		"....KRK....",
		".....K.....",
	};
	static const char heart_hollow[10][12] = {
		".RRR...RRR.",
		"R...R.R...R",
		"R....R....R",
		"R.........R",
		"R.........R",
		".R.......R.",
		"..R.....R..",
		"...R...R...",
		"....R.R....",
		".....R.....",
	};
	const char (*rows)[12] = solid ? heart_solid : heart_hollow;

	for (uint16_t r = 0U; r < 10U; r++) {
		for (uint16_t c = 0U; c < 11U; c++) {
			char ch = rows[r][c];

			if (ch == 'K') {
				lpm_fb_set_pixel((uint16_t)(x + c), (uint16_t)(y + r), LPM_BLACK);
			} else if (ch == 'R') {
				lpm_fb_set_pixel((uint16_t)(x + c), (uint16_t)(y + r), LPM_RED);
			}
		}
	}
}

static void format_duration_str(uint32_t sec, char *out, size_t cap)
{
	uint32_t hrs = MIN(sec / 3600U, 99U);
	uint32_t mins = (sec % 3600U) / 60U;
	uint32_t rem_s = sec % 60U;

	if (hrs > 0U) {
		snprintf(out, cap, "%u:%02u:%02u",
			 (unsigned int)hrs, (unsigned int)mins, (unsigned int)rem_s);
	} else {
		snprintf(out, cap, "%02u:%02u",
			 (unsigned int)mins, (unsigned int)rem_s);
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

static void render_pause_popup(uint32_t elapsed_sec)
{
	const uint16_t px = 18U;
	const uint16_t py = 27U;
	const uint16_t pw = 140U;
	const uint16_t ph = 140U;

	gfx_fill_rect((uint16_t)(px + 3U), (uint16_t)(py + 3U), pw, ph, LPM_BLACK);
	gfx_fill_rect(px, py, pw, ph, LPM_WHITE);
	gfx_draw_rect(px, py, pw, ph, 2U, LPM_BLACK);

	/* Black header with PAUSED + active duration */
	gfx_fill_rect((uint16_t)(px + 2U), (uint16_t)(py + 2U),
		      (uint16_t)(pw - 4U), 24U, LPM_BLACK);

	char dur[16];
	char hdr[28];

	format_duration_str(elapsed_sec, dur, sizeof(dur));
	snprintf(hdr, sizeof(hdr), "PAUSED %s", dur);
	uint16_t hw = ui_text_width(hdr, 1U);

	ui_draw_text((uint16_t)(px + (pw - hw) / 2U), (uint16_t)(py + 10U),
		     hdr, LPM_YELLOW, LPM_BLACK, 1U);

	static const char *const opts[PAUSE_OPT_COUNT] = {
		"CLOSE",
		"SAVE",
		"DISCARD",
	};
	const uint16_t opt_x = (uint16_t)(px + 12U);
	const uint16_t opt_w = (uint16_t)(pw - 24U);
	const uint16_t opt_h = 26U;

	for (uint8_t i = 0U; i < (uint8_t)PAUSE_OPT_COUNT; i++) {
		uint16_t oy = (uint16_t)(py + 34U + i * 33U);
		bool sel = (pause_cursor == i);
		uint8_t bg = sel ? LPM_BLACK : LPM_WHITE;
		uint8_t fg = sel ? LPM_WHITE : ((i == (uint8_t)PAUSE_OPT_DISCARD) ? LPM_RED : LPM_BLACK);
		uint8_t bar_col = (i == (uint8_t)PAUSE_OPT_DISCARD) ? LPM_RED : LPM_YELLOW;
		uint16_t tw = ui_text_width_compact2x(opts[i]);

		gfx_fill_chamfer_box(opt_x, oy, opt_w, opt_h, bg, LPM_BLACK);
		if (sel) {
			gfx_fill_rect((uint16_t)(opt_x + 5U), (uint16_t)(oy + 6U),
				      3U, 14U, bar_col);
		}
		ui_draw_text_compact2x((uint16_t)(opt_x + (opt_w - tw) / 2U),
				       (uint16_t)(oy + 6U), opts[i], fg, bg);
	}
}

static void render_discard_popup(void)
{
	const uint16_t px = 18U;
	const uint16_t py = 34U;
	const uint16_t pw = 140U;
	const uint16_t ph = 110U;

	gfx_fill_rect((uint16_t)(px + 3U), (uint16_t)(py + 3U), pw, ph, LPM_BLACK);
	gfx_fill_rect(px, py, pw, ph, LPM_WHITE);
	gfx_draw_rect(px, py, pw, ph, 2U, LPM_BLACK);

	/* Red header for destructive confirmation */
	gfx_fill_rect((uint16_t)(px + 2U), (uint16_t)(py + 2U),
		      (uint16_t)(pw - 4U), 24U, LPM_RED);
	const char *title = "DISCARD?";
	uint16_t tw = ui_text_width_compact2x(title);

	ui_draw_text_compact2x((uint16_t)(px + (pw - tw) / 2U), (uint16_t)(py + 7U),
			       title, LPM_WHITE, LPM_RED);

	const uint16_t opt_x = (uint16_t)(px + 14U);
	const uint16_t opt_w = (uint16_t)(pw - 28U);
	const uint16_t opt_h = 26U;

	/* YES (top option) */
	uint16_t yes_y = (uint16_t)(py + 34U);
	uint8_t yes_bg = discard_yes ? LPM_BLACK : LPM_WHITE;
	uint8_t yes_fg = discard_yes ? LPM_WHITE : LPM_BLACK;
	uint16_t yes_tw = ui_text_width_compact2x("YES");

	gfx_fill_chamfer_box(opt_x, yes_y, opt_w, opt_h, yes_bg, LPM_BLACK);
	if (discard_yes) {
		gfx_fill_rect((uint16_t)(opt_x + 5U), (uint16_t)(yes_y + 6U), 3U, 14U, LPM_RED);
	}
	ui_draw_text_compact2x((uint16_t)(opt_x + (opt_w - yes_tw) / 2U),
			       (uint16_t)(yes_y + 6U), "YES", yes_fg, yes_bg);

	/* NO (bottom option, default) */
	uint16_t no_y = (uint16_t)(py + 66U);
	uint8_t no_bg = !discard_yes ? LPM_BLACK : LPM_WHITE;
	uint8_t no_fg = !discard_yes ? LPM_WHITE : LPM_BLACK;
	uint16_t no_tw = ui_text_width_compact2x("NO");

	gfx_fill_chamfer_box(opt_x, no_y, opt_w, opt_h, no_bg, LPM_BLACK);
	if (!discard_yes) {
		gfx_fill_rect((uint16_t)(opt_x + 5U), (uint16_t)(no_y + 6U), 3U, 14U, LPM_YELLOW);
	}
	ui_draw_text_compact2x((uint16_t)(opt_x + (opt_w - no_tw) / 2U),
			       (uint16_t)(no_y + 6U), "NO", no_fg, no_bg);
}

static void sports_on_render(enum watch_power_state pwr_state)
{
	ARG_UNUSED(pwr_state);

	sports_refresh_snapshots();

	struct sports_session_snapshot sess;

	sports_mgr_get_snapshot(&sess);
	if (sess.state == SPORTS_SESSION_IDLE && overlay_mode != SPORTS_OVERLAY_NONE) {
		overlay_mode = SPORTS_OVERLAY_NONE;
	}

	gfx_clear(LPM_WHITE);

	/* 1. Top Status Bar (`y = 0..23`) with live BPM-flashing heart when connected */
	ui_draw_status_bar(&sp_ble, &sp_pwr);

	/* 2. Session State Badge (left, PAUSED only) & Top-Right Action Pill (`y = 26..40`) */
	if (overlay_mode == SPORTS_OVERLAY_NONE) {
		const char *act_lbl = "START";
		uint8_t act_fill = LPM_GREEN;

		if (sess.state == SPORTS_SESSION_RUNNING) {
			act_lbl = "PAUSE";
			act_fill = LPM_YELLOW;
		} else if (sess.state == SPORTS_SESSION_PAUSED) {
			const char *st_lbl = "PAUSED";
			uint16_t st_w = (uint16_t)(ui_text_width(st_lbl, 1U) + 10U);

			gfx_fill_chamfer_box(8U, 26U, st_w, 14U, LPM_YELLOW, LPM_BLACK);
			ui_draw_text(13U, 30U, st_lbl, LPM_BLACK, LPM_YELLOW, 1U);

			act_lbl = "CONT";
			act_fill = LPM_GREEN;
		}

		uint16_t act_w = (uint16_t)(ui_text_width(act_lbl, 1U) + 10U);
		uint16_t act_x = (uint16_t)(168U - act_w);

		gfx_fill_chamfer_box(act_x, 26U, act_w, 14U, act_fill, LPM_BLACK);
		ui_draw_text((uint16_t)(act_x + 5U), 30U, act_lbl, LPM_BLACK, act_fill, 1U);
	}

	/* 3. Hero Heart Rate (`y = 44..84`): 40 px blocky numerals + Heart & BPM unit */
	bool hr_valid = (sp_hr.state == WATCH_HR_STATE_CONNECTED && sp_hr.bpm > 0U);
	char bpm_str[8];

	if (hr_valid) {
		snprintf(bpm_str, sizeof(bpm_str), "%u", (unsigned int)sp_hr.bpm);
	} else {
		snprintf(bpm_str, sizeof(bpm_str), "--");
	}

	uint16_t num_w = ui_big_num_width(bpm_str);
	uint16_t unit_w = ui_text_width("BPM", 1U); /* 17 px */
	uint16_t gap = 8U;
	uint16_t total_hr_w = (uint16_t)(num_w + gap + unit_w);
	uint16_t hr_x0 = (total_hr_w < LPM_WIDTH)
		? (uint16_t)((LPM_WIDTH - total_hr_w) / 2U)
		: 8U;

	ui_draw_big_num(hr_x0, 44U, bpm_str, hr_valid ? LPM_BLACK : LPM_RED);

	uint16_t unit_x = (uint16_t)(hr_x0 + num_w + gap);
	bool beat_solid = hr_valid ? hr_mgr_get_heart_flash_phase(NULL) : false;

	draw_sports_heart_icon((uint16_t)(unit_x + 3U), 51U, beat_solid);
	ui_draw_text(unit_x, 68U, "BPM", LPM_RED, LPM_WHITE, 1U);

	/* 4. Hero Active Duration (`y = 88..126`): label + bold scale=3 MM:SS / H:MM:SS */
	gfx_fill_rect(8U, 88U, 160U, 1U, LPM_BLACK);
	ui_draw_text_centered(92U, "DURATION", LPM_BLUE, LPM_WHITE, 1U);

	char dur_buf[16];

	format_duration_str(sess.elapsed_sec, dur_buf, sizeof(dur_buf));
	ui_draw_text_centered(103U, dur_buf, LPM_BLACK, LPM_WHITE, 3U);

	/* 5. Bottom 2-Column Strip (`y = 130..175`): TIME OF DAY | HR SENSOR BATTERY % */
	gfx_fill_rect(6U, 130U, 164U, 2U, LPM_BLACK);
	gfx_draw_vline(88U, 136U, 34U, LPM_BLACK);

	char tod_buf[8];
	char hr_bat_buf[8];
	uint8_t hr_bat_col = LPM_BLACK;

	snprintf(tod_buf, sizeof(tod_buf), "%02u:%02u",
		 (unsigned int)(sp_time.hour % 24U),
		 (unsigned int)(sp_time.min % 60U));

	if (sp_hr.state == WATCH_HR_STATE_CONNECTED && sp_hr.batt_pct <= 100U) {
		snprintf(hr_bat_buf, sizeof(hr_bat_buf), "%u%%", (unsigned int)sp_hr.batt_pct);
		if (sp_hr.batt_pct <= 15U) {
			hr_bat_col = LPM_RED;
		}
	} else {
		snprintf(hr_bat_buf, sizeof(hr_bat_buf), "--%%");
	}

	draw_col_label_1x(6U,  80U, 138U, "TIME",    LPM_BLACK);
	draw_col_label_1x(90U, 80U, 138U, "HR BATT", LPM_RED);

	draw_col_val_c2x(6U,  80U, 152U, tod_buf,    LPM_BLACK);
	draw_col_val_c2x(90U, 80U, 152U, hr_bat_buf, hr_bat_col);

	/* 6. Modal Overlays (Pause Popup OR Discard Confirmation Popup) */
	if (overlay_mode == SPORTS_OVERLAY_PAUSE) {
		render_pause_popup(sess.elapsed_sec);
	} else if (overlay_mode == SPORTS_OVERLAY_DISCARD) {
		render_discard_popup();
	}
}

/* Symbol `app_01a_sports` sorts immediately after `app_01_cube_3d` and before `app_01b_tunes` */
WATCH_APP_DEFINE(app_01a_sports,
	.name = "Sports",
	.active_tick_ms = 0U, /* Driven by chan_hr, 1 Hz session timer, & exact beat-edge wakeups */
	.inactivity_timeout_ms = 60000U,
	.sensor_leases = WATCH_LEASE_NONE,
	.on_enter = sports_on_enter,
	.on_exit = sports_on_exit,
	.on_event = sports_on_event,
	.on_input = sports_on_input,
	.on_render = sports_on_render,
);
