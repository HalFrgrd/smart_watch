/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Sports Activity Screen (Immediately after 3D Cube)
 *
 * Displays:
 *   - Top Status Bar (with BPM-flashing heart icon when HR sensor connected)
 *   - Big Heart Rate (50 px blocky numerals) & large START / PAUSE / CONT action pill
 *   - Big Active Activity Duration (MM:SS or H:MM:SS, pauses when paused)
 *   - Time of Day (HH:MM) & HR Sensor Battery %
 *
 * Controls:
 *   - SW_1 (Top-Right) short : Start / Pause / Continue (on dashboard), Confirm popup item,
 *                              Enter selection mode (on Recent Sessions), or Open inspection
 *   - SW_1 (Top-Right) hold  : Pause (if running) & open PAUSED menu (CLOSE / SAVE / DISCARD)
 *   - SW_2 (Top-Left)        : Toggle Dashboard <-> Recent Sessions; scroll up in menus/list
 *                              (Hold 600ms -> global 5s backlight)
 *   - SW_3 (Bottom-Left)     : Toggle Dashboard <-> Recent Sessions; scroll down in menus/list
 *                              (Hold 600ms on dashboard -> quick-connect saved HR sensor)
 *   - SW_4 (Bottom-Right)    : Closes active popup; exits Inspection -> Selection -> Dashboard;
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

#include <math.h>
#include <stdio.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/util.h>

enum sports_view_mode {
	SPORTS_VIEW_DASHBOARD      = 0,
	SPORTS_VIEW_HISTORY_BROWSE = 1,
	SPORTS_VIEW_HISTORY_SELECT = 2,
	SPORTS_VIEW_HISTORY_DETAIL = 3,
};

enum sports_overlay_mode {
	SPORTS_OVERLAY_NONE       = 0,
	SPORTS_OVERLAY_PAUSE      = 1,
	SPORTS_OVERLAY_DISCARD    = 2,
	SPORTS_OVERLAY_HR_CONNECT = 3,
};

enum sports_pause_option {
	PAUSE_OPT_CLOSE   = 0,
	PAUSE_OPT_SAVE    = 1,
	PAUSE_OPT_DISCARD = 2,
	PAUSE_OPT_COUNT   = 3,
};

#define HIST_VISIBLE_ROWS 4U
#define HIST_ROW_Y0       23U
#define HIST_ROW_PITCH    37U
#define HIST_ROW_H        34U

static struct watch_ble_msg sp_ble;
static struct watch_power_msg sp_pwr;
static struct watch_time_msg sp_time;
static struct watch_hr_msg sp_hr;
static enum sports_view_mode view_mode = SPORTS_VIEW_DASHBOARD;
static enum sports_overlay_mode overlay_mode = SPORTS_OVERLAY_NONE;
static uint8_t pause_cursor;
static bool discard_yes;
static uint8_t hr_connect_cursor;
static uint8_t hist_cursor;
static uint8_t hist_scroll_top;

static void sync_hist_scroll(size_t count)
{
	if (count == 0U) {
		hist_cursor = 0U;
		hist_scroll_top = 0U;
		return;
	}
	if (hist_cursor >= (uint8_t)count) {
		hist_cursor = (uint8_t)(count - 1U);
	}
	if (hist_cursor < hist_scroll_top) {
		hist_scroll_top = hist_cursor;
	} else if (hist_cursor >= (uint8_t)(hist_scroll_top + HIST_VISIBLE_ROWS)) {
		hist_scroll_top = (uint8_t)(hist_cursor - HIST_VISIBLE_ROWS + 1U);
	}
	if (count <= HIST_VISIBLE_ROWS) {
		hist_scroll_top = 0U;
	} else if ((size_t)hist_scroll_top + HIST_VISIBLE_ROWS > count) {
		hist_scroll_top = (uint8_t)(count - HIST_VISIBLE_ROWS);
	}
}

bool sports_app_needs_1hz_tick(void)
{
	return (view_mode == SPORTS_VIEW_DASHBOARD) &&
	       (sports_mgr_get_state() == SPORTS_SESSION_RUNNING);
}

bool sports_app_needs_anim(void)
{
	if (view_mode != SPORTS_VIEW_DASHBOARD) {
		return false;
	}
	struct watch_hr_msg h;

	hr_mgr_get_snapshot(&h);
	return (h.state == WATCH_HR_STATE_CONNECTING);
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
	view_mode = SPORTS_VIEW_DASHBOARD;
	overlay_mode = SPORTS_OVERLAY_NONE;
	power_mgr_request_immediate_publish();
}

static void sports_on_exit(void)
{
	view_mode = SPORTS_VIEW_DASHBOARD;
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
	case WATCH_EVT_HR: {
		enum watch_hr_state prev_st = sp_hr.state;

		sp_hr = evt->data->hr;
		if (overlay_mode == SPORTS_OVERLAY_HR_CONNECT) {
			if (sp_hr.state == WATCH_HR_STATE_CONNECTED &&
			    sports_mgr_get_state() == SPORTS_SESSION_IDLE) {
				/* HR sensor connected -> automatically start the workout! */
				overlay_mode = SPORTS_OVERLAY_NONE;
				sports_mgr_start();
				feedback_mgr_chirp();
			} else if (prev_st == WATCH_HR_STATE_CONNECTING &&
				   sp_hr.state != WATCH_HR_STATE_CONNECTING) {
				/* Timed out -> default selection to RETRY */
				hr_connect_cursor = 0U;
			}
		}
		return true;
	}
	default:
		return false;
	}
}

static bool sports_on_input(const struct watch_input_msg *input)
{
	if (input == NULL) {
		return false;
	}

	/* Long-hold controls on main dashboard (always preserve SW_2 long-hold 5s backlight) */
	if (input->type == WATCH_INPUT_LONG_PRESS) {
		if (view_mode == SPORTS_VIEW_DASHBOARD && overlay_mode == SPORTS_OVERLAY_NONE) {
			if (input->button == WATCH_BTN_SW1_TOP_RIGHT) {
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
			} else if (input->button == WATCH_BTN_SW3_BOTTOM_LEFT) {
				hr_mgr_get_snapshot(&sp_hr);
				if (sp_hr.state != WATCH_HR_STATE_CONNECTED &&
				    sp_hr.state != WATCH_HR_STATE_CONNECTING &&
				    hr_mgr_connect_saved() == 0) {
					sports_refresh_snapshots();
					feedback_mgr_click();
					return true;
				}
			}
		}
		return false;
	}

	if (input->type != WATCH_INPUT_SHORT_PRESS) {
		return false; /* Ignore REPEAT so holding SW_1 never double-triggers */
	}

	/* Recent Sessions Inspection View */
	if (view_mode == SPORTS_VIEW_HISTORY_DETAIL) {
		if (input->button == WATCH_BTN_SW4_BOTTOM_RIGHT) {
			view_mode = SPORTS_VIEW_HISTORY_SELECT;
			feedback_mgr_click();
			return true;
		}
		return true;
	}

	/* Recent Sessions List Selection Mode */
	if (view_mode == SPORTS_VIEW_HISTORY_SELECT) {
		if (input->button == WATCH_BTN_SW4_BOTTOM_RIGHT) {
			/* Second bottom-right exits selection and returns to main Sports screen */
			view_mode = SPORTS_VIEW_DASHBOARD;
			feedback_mgr_click();
			return true;
		}
		size_t count = sports_mgr_get_history_count();

		if (count == 0U) {
			view_mode = SPORTS_VIEW_HISTORY_BROWSE;
			return true;
		}
		if (input->button == WATCH_BTN_SW2_TOP_LEFT) {
			hist_cursor = (hist_cursor == 0U)
				? (uint8_t)(count - 1U)
				: (uint8_t)(hist_cursor - 1U);
			sync_hist_scroll(count);
			feedback_mgr_click();
			return true;
		}
		if (input->button == WATCH_BTN_SW3_BOTTOM_LEFT) {
			hist_cursor = (uint8_t)((hist_cursor + 1U) % count);
			sync_hist_scroll(count);
			feedback_mgr_click();
			return true;
		}
		if (input->button == WATCH_BTN_SW1_TOP_RIGHT) {
			sync_hist_scroll(count);
			view_mode = SPORTS_VIEW_HISTORY_DETAIL;
			feedback_mgr_click();
			return true;
		}
		return true;
	}

	/* Recent Sessions Overview (Page-Browse Mode, matches Weather Stats <-> Radar) */
	if (view_mode == SPORTS_VIEW_HISTORY_BROWSE) {
		if (input->button == WATCH_BTN_SW2_TOP_LEFT ||
		    input->button == WATCH_BTN_SW3_BOTTOM_LEFT) {
			view_mode = SPORTS_VIEW_DASHBOARD;
			feedback_mgr_click();
			return true;
		}
		if (input->button == WATCH_BTN_SW1_TOP_RIGHT) {
			size_t count = sports_mgr_get_history_count();

			if (count > 0U) {
				hist_cursor = 0U;
				hist_scroll_top = 0U;
				view_mode = SPORTS_VIEW_HISTORY_SELECT;
				feedback_mgr_click();
			}
			return true;
		}
		return false; /* SW_4 cycles to next watch app */
	}

	/* 0. HR Connect Pre-Start Popup (Connecting / Retry / Start Without HR) */
	if (overlay_mode == SPORTS_OVERLAY_HR_CONNECT) {
		hr_mgr_get_snapshot(&sp_hr);
		bool has_saved = hr_mgr_has_saved_sensor(NULL, 0U);
		bool connecting = (sp_hr.state == WATCH_HR_STATE_CONNECTING);

		if (input->button == WATCH_BTN_SW4_BOTTOM_RIGHT) {
			feedback_mgr_click();
			overlay_mode = SPORTS_OVERLAY_NONE;
			return true;
		}

		if (connecting) {
			if (input->button == WATCH_BTN_SW1_TOP_RIGHT) {
				/* Single highlighted action while connecting: START NO HR */
				hr_mgr_disconnect();
				overlay_mode = SPORTS_OVERLAY_NONE;
				sports_mgr_start();
				feedback_mgr_chirp();
				return true;
			}
			return true;
		}

		if (input->button == WATCH_BTN_SW2_TOP_LEFT ||
		    input->button == WATCH_BTN_SW3_BOTTOM_LEFT) {
			feedback_mgr_click();
			hr_connect_cursor = (hr_connect_cursor == 0U) ? 1U : 0U;
			return true;
		}

		if (input->button == WATCH_BTN_SW1_TOP_RIGHT) {
			if (has_saved) {
				if (hr_connect_cursor == 0U) {
					/* RETRY connecting to saved HR sensor */
					(void)hr_mgr_connect_saved();
					sports_refresh_snapshots();
					feedback_mgr_click();
				} else {
					/* START NO HR */
					hr_mgr_disconnect();
					overlay_mode = SPORTS_OVERLAY_NONE;
					sports_mgr_start();
					feedback_mgr_chirp();
				}
			} else {
				if (hr_connect_cursor == 0U) {
					/* START NO HR */
					overlay_mode = SPORTS_OVERLAY_NONE;
					sports_mgr_start();
					feedback_mgr_chirp();
				} else {
					/* CANCEL */
					overlay_mode = SPORTS_OVERLAY_NONE;
					feedback_mgr_click();
				}
			}
			return true;
		}
		return true;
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
			hr_mgr_get_snapshot(&sp_hr);
			if (sp_hr.state == WATCH_HR_STATE_CONNECTED) {
				sports_mgr_start();
				feedback_mgr_chirp();
			} else {
				/* Attempt saved HR connect with option to start without HR */
				hr_connect_cursor = 0U;
				overlay_mode = SPORTS_OVERLAY_HR_CONNECT;
				if (hr_mgr_has_saved_sensor(NULL, 0U) &&
				    sp_hr.state != WATCH_HR_STATE_CONNECTING) {
					(void)hr_mgr_connect_saved();
				}
				sports_refresh_snapshots();
				feedback_mgr_click();
			}
		} else if (st == SPORTS_SESSION_RUNNING) {
			sports_mgr_pause();
			feedback_mgr_click();
		} else {
			sports_mgr_resume();
			feedback_mgr_chirp();
		}
		return true;
	}

	/* SW_2 / SW_3 short press on dashboard: switch to Recent Sessions sub-screen */
	if (input->button == WATCH_BTN_SW2_TOP_LEFT ||
	    input->button == WATCH_BTN_SW3_BOTTOM_LEFT) {
		hist_cursor = 0U;
		hist_scroll_top = 0U;
		view_mode = SPORTS_VIEW_HISTORY_BROWSE;
		feedback_mgr_click();
		return true;
	}

	return false;
}

static void draw_pill_play_icon(uint16_t x, uint16_t y, uint8_t color)
{
	/* Crisp 13x15 right-pointing play triangle */
	for (uint16_t dy = 0U; dy < 15U; dy++) {
		uint16_t d = (dy <= 7U) ? dy : (uint16_t)(14U - dy);
		uint16_t len = (uint16_t)((d * 11U) / 7U + 2U);

		gfx_draw_hline(x, (uint16_t)(y + dy), len, color);
	}
}

static void draw_pill_pause_icon(uint16_t x, uint16_t y, uint8_t color)
{
	/* Crisp 14x15 double vertical pause bars (4px bars + 6px gap) */
	gfx_fill_rect(x, y, 4U, 15U, color);
	gfx_fill_rect((uint16_t)(x + 10U), y, 4U, 15U, color);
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

static void draw_mini_heart(uint16_t x, uint16_t y, uint8_t color)
{
	/* Crisp 7x6 pixel heart glyph */
	static const uint8_t rows[6] = {
		0x36U, /* .##.##. */
		0x7FU, /* ####### */
		0x7FU, /* ####### */
		0x3EU, /* .#####. */
		0x1CU, /* ..###.. */
		0x08U, /* ...#... */
	};

	for (uint16_t r = 0U; r < 6U; r++) {
		uint8_t bits = rows[r];

		for (uint16_t c = 0U; c < 7U; c++) {
			if ((bits & (1U << (6U - c))) != 0U) {
				lpm_fb_set_pixel((uint16_t)(x + c), (uint16_t)(y + r), color);
			}
		}
	}
}

static void draw_subscreen_header(const char *title, const char *badge,
				  uint8_t badge_bg, uint8_t badge_fg)
{
	gfx_fill_rect(0U, 0U, LPM_WIDTH, 18U, LPM_BLACK);
	/* Inset +12 px from left edge to clear top-left case corner */
	ui_draw_text(12U, 6U, title, LPM_WHITE, LPM_BLACK, 1U);

	if (badge != NULL && badge[0] != '\0') {
		uint16_t bw = (uint16_t)(ui_text_width(badge, 1U) + 8U);
		uint16_t bx = (uint16_t)(LPM_WIDTH - bw - 4U);

		gfx_fill_rect(bx, 3U, bw, 12U, badge_bg);
		ui_draw_text((uint16_t)(bx + 4U), 6U, badge, badge_fg, badge_bg, 1U);
	}
}

static void format_session_date_time(const struct sports_history_entry *e,
				     char *out, size_t cap)
{
	if (e->start_utc_sec >= 1700000000LL) {
		struct watch_time_msg tm;

		time_mgr_utc_sec_to_local(e->start_utc_sec, &tm);
		snprintf(out, cap, "%s %02u %02u:%02u",
			 time_mgr_month_short(tm.month),
			 (unsigned int)tm.mday,
			 (unsigned int)tm.hour,
			 (unsigned int)tm.min);
	} else {
		snprintf(out, cap, "SESSION #%u", (unsigned int)e->session_id);
	}
}

static void format_axis_dur(uint32_t sec, uint32_t total_sec, char *out, size_t cap)
{
	if (total_sec < 60U) {
		snprintf(out, cap, "%uS", (unsigned int)sec);
	} else if (total_sec < 1200U) {
		snprintf(out, cap, "%u:%02u",
			 (unsigned int)(sec / 60U), (unsigned int)(sec % 60U));
	} else if (sec < 3600U) {
		snprintf(out, cap, "%uM", (unsigned int)((sec + 30U) / 60U));
	} else {
		uint32_t mins = (sec + 30U) / 60U;

		snprintf(out, cap, "%uH%02u",
			 (unsigned int)(mins / 60U), (unsigned int)(mins % 60U));
	}
}

static void snap_hr_axis_bounds(uint8_t raw_min, uint8_t raw_max, int *lo_out, int *hi_out)
{
	int step = 10;
	const int min_span = 20;
	const int bound_lo = 40;
	const int bound_hi = 220;

	int lo = (int)floorf((float)raw_min / (float)step) * step;
	int hi = (int)ceilf((float)raw_max / (float)step) * step;

	if ((hi - lo) > (step * 8)) {
		step *= 2;
		lo = (int)floorf((float)raw_min / (float)step) * step;
		hi = (int)ceilf((float)raw_max / (float)step) * step;
	}
	if ((hi - lo) < min_span) {
		int mid = (lo + hi) / 2;

		lo = mid - (min_span / 2);
		lo = (lo / step) * step;
		hi = lo + min_span;
	}
	if ((((hi - lo) / step) & 1) != 0) {
		hi += step;
	}

	int span = hi - lo;

	if (hi > bound_hi) {
		hi = bound_hi;
		lo = hi - span;
	}
	if (lo < bound_lo) {
		lo = bound_lo;
		hi = lo + span;
		if (hi > bound_hi) {
			hi = bound_hi;
		}
	}

	*lo_out = lo;
	*hi_out = hi;
}

static void render_history_list(bool selecting)
{
	size_t count = sports_mgr_get_history_count();

	sync_hist_scroll(count);
	gfx_clear(LPM_WHITE);

	char badge[12] = { 0 };

	if (selecting && count > 0U) {
		snprintf(badge, sizeof(badge), "%u/%u",
			 (unsigned int)(hist_cursor + 1U), (unsigned int)count);
		draw_subscreen_header("SESSIONS", badge, LPM_YELLOW, LPM_BLACK);
		gfx_draw_scrollbar(2U, 22U, 148U, hist_cursor, (uint16_t)count);
	} else {
		if (count > 0U) {
			snprintf(badge, sizeof(badge), "%u", (unsigned int)count);
		}
		draw_subscreen_header("SESSIONS", badge, LPM_CYAN, LPM_BLACK);
		gfx_draw_scrollbar(2U, 22U, 148U, 1U, 2U);
	}

	if (count == 0U) {
		const char *msg = "NO SESSIONS";
		uint16_t mw = ui_text_width_compact2x(msg);

		ui_draw_text_compact2x((uint16_t)((LPM_WIDTH - mw) / 2U), 74U,
				       msg, LPM_BLACK, LPM_WHITE);
		ui_draw_text_centered(96U, "LAST 5 LOGS", LPM_BLUE, LPM_WHITE, 1U);
		return;
	}

	for (uint8_t slot = 0U; slot < HIST_VISIBLE_ROWS; slot++) {
		size_t idx = (size_t)hist_scroll_top + (size_t)slot;

		if (idx >= count) {
			break;
		}

		struct sports_history_entry e;

		if (!sports_mgr_get_history_at(idx, &e)) {
			break;
		}

		uint16_t ry = (uint16_t)(HIST_ROW_Y0 + (uint16_t)slot * HIST_ROW_PITCH);
		bool sel = (selecting && idx == (size_t)hist_cursor);
		bool next_sel = (selecting && (idx + 1U) == (size_t)hist_cursor);

		uint8_t bg = sel ? LPM_BLACK : LPM_WHITE;
		uint8_t date_col = sel ? LPM_YELLOW : LPM_BLUE;
		uint8_t max_col = sel ? LPM_CYAN : LPM_BLACK;
		uint8_t dur_col = sel ? LPM_WHITE : LPM_BLACK;
		uint8_t bpm_col = sel ? LPM_WHITE : LPM_BLACK;

		if (sel) {
			gfx_fill_chamfer_box(9U, ry, 164U, HIST_ROW_H, LPM_BLACK, LPM_BLACK);
			gfx_fill_rect(13U, (uint16_t)(ry + 6U), 3U, 22U, LPM_YELLOW);
		} else if ((slot + 1U) < HIST_VISIBLE_ROWS && (idx + 1U) < count && !next_sel) {
			gfx_draw_hline(12U, (uint16_t)(ry + HIST_ROW_H + 1U), 158U, LPM_BLACK);
		}

		char dt_buf[20];
		char max_buf[12];
		char dur_buf[16];
		char bpm_buf[8];

		format_session_date_time(&e, dt_buf, sizeof(dt_buf));
		format_duration_str(e.duration_sec, dur_buf, sizeof(dur_buf));

		if (e.max_bpm > 0U) {
			snprintf(max_buf, sizeof(max_buf), "MAX %u", (unsigned int)e.max_bpm);
		} else {
			snprintf(max_buf, sizeof(max_buf), "NO HR");
			max_col = sel ? LPM_YELLOW : LPM_RED;
		}

		if (e.avg_bpm > 0U) {
			snprintf(bpm_buf, sizeof(bpm_buf), "%u", (unsigned int)e.avg_bpm);
		} else {
			snprintf(bpm_buf, sizeof(bpm_buf), "--");
		}

		/* Top line: start date/time (left) + peak BPM (right) */
		ui_draw_text(19U, (uint16_t)(ry + 4U), dt_buf, date_col, bg, 1U);
		uint16_t mw = ui_text_width(max_buf, 1U);

		ui_draw_text((uint16_t)(168U - mw), (uint16_t)(ry + 4U),
			     max_buf, max_col, bg, 1U);

		/* Bottom line: active duration (left) + heart & avg BPM (right) */
		ui_draw_text_compact2x(19U, (uint16_t)(ry + 16U), dur_buf, dur_col, bg);

		uint16_t bw = ui_text_width_compact2x(bpm_buf);
		uint16_t bx = (uint16_t)(168U - bw);

		ui_draw_text_compact2x(bx, (uint16_t)(ry + 16U), bpm_buf, bpm_col, bg);
		if (e.avg_bpm > 0U && bx >= 10U) {
			draw_mini_heart((uint16_t)(bx - 10U), (uint16_t)(ry + 20U), LPM_RED);
		}
	}
}

static void render_history_detail(void)
{
	struct sports_history_entry e;

	if (!sports_mgr_get_history_at((size_t)hist_cursor, &e)) {
		view_mode = SPORTS_VIEW_HISTORY_BROWSE;
		render_history_list(false);
		return;
	}

	gfx_clear(LPM_WHITE);

	/* 1. Black Header: session date/time + yellow active duration pill */
	char dt_buf[20];
	char dur_buf[16];

	format_session_date_time(&e, dt_buf, sizeof(dt_buf));
	format_duration_str(e.duration_sec, dur_buf, sizeof(dur_buf));
	draw_subscreen_header(dt_buf, dur_buf, LPM_YELLOW, LPM_BLACK);

	/* 2. Compact Heart Rate Graph (`x = 23..171`, `y = 23..101`, `w = 149`, `h = 79`) */
	const uint16_t gx = 23U;
	const uint16_t gy = 23U;
	const uint16_t gw = 149U;
	const uint16_t gh = 79U;

	gfx_draw_rect(gx, gy, gw, gh, 1U, LPM_BLACK);

	if (e.hr_point_count == 0U) {
		uint16_t ndw = ui_text_width("NO HR DATA", 1U);

		ui_draw_text((uint16_t)(gx + (gw - ndw) / 2U),
			     (uint16_t)(gy + gh / 2U - 3U),
			     "NO HR DATA", LPM_BLACK, LPM_WHITE, 1U);
	} else {
		uint16_t mid_y = (uint16_t)(gy + gh / 2U);

		for (uint16_t dx = (uint16_t)(gx + 3U); dx < (uint16_t)(gx + gw - 2U); dx += 4U) {
			lpm_fb_set_pixel(dx, mid_y, LPM_BLACK);
		}

		uint8_t p_min = e.hr_points[0];
		uint8_t p_max = e.hr_points[0];

		for (uint8_t i = 1U; i < e.hr_point_count; i++) {
			if (e.hr_points[i] < p_min) {
				p_min = e.hr_points[i];
			}
			if (e.hr_points[i] > p_max) {
				p_max = e.hr_points[i];
			}
		}

		int y_lo = 60;
		int y_hi = 180;

		snap_hr_axis_bounds(p_min, p_max, &y_lo, &y_hi);

		/* Y-axis BPM ticks (top / mid / bottom) */
		int y_vals[3] = { y_hi, (y_lo + y_hi) / 2, y_lo };
		uint16_t y_pos[3] = {
			gy,
			(uint16_t)(gy + gh / 2U - 3U),
			(uint16_t)(gy + gh - 7U),
		};

		for (int i = 0; i < 3; i++) {
			char ybuf[8];

			snprintf(ybuf, sizeof(ybuf), "%d", y_vals[i]);
			uint16_t lw = ui_text_width(ybuf, 1U);
			uint16_t lx = (gx > (uint16_t)(lw + 2U))
				? (uint16_t)(gx - lw - 2U)
				: 1U;

			ui_draw_text(lx, y_pos[i], ybuf, LPM_BLACK, LPM_WHITE, 1U);
		}

		int plot_x0 = (int)gx + 3;
		int plot_w  = (int)gw - 8;
		int plot_y0 = (int)gy + 3;
		int plot_h  = (int)gh - 8;
		float lo = (float)y_lo;
		float hi = (float)((y_hi > y_lo) ? y_hi : (y_lo + 1));

		if (e.hr_point_count == 1U) {
			float norm = CLAMP(((float)e.hr_points[0] - lo) / (hi - lo), 0.0f, 1.0f);
			int py = plot_y0 + plot_h - (int)lroundf(norm * (float)plot_h);

			lpm_fb_draw_line_thick((int16_t)plot_x0, (int16_t)py,
					       (int16_t)(plot_x0 + plot_w), (int16_t)py, LPM_RED);
		} else {
			int prev_px = plot_x0;
			int prev_py = plot_y0 + plot_h / 2;

			for (uint8_t i = 0U; i < e.hr_point_count; i++) {
				float norm = CLAMP(((float)e.hr_points[i] - lo) / (hi - lo),
						   0.0f, 1.0f);
				int px = plot_x0 +
					 (int)(((uint32_t)i * (uint32_t)plot_w +
						(uint32_t)(e.hr_point_count - 1U) / 2U) /
					       (uint32_t)(e.hr_point_count - 1U));
				int py = plot_y0 + plot_h - (int)lroundf(norm * (float)plot_h);

				if (i > 0U) {
					lpm_fb_draw_line_thick((int16_t)prev_px, (int16_t)prev_py,
							       (int16_t)px, (int16_t)py, LPM_RED);
				}
				prev_px = px;
				prev_py = py;
			}
		}
	}

	/* 3. X-axis Elapsed Time Labels (`y = 104`) */
	uint16_t xly = (uint16_t)(gy + gh + 2U);
	char mid_lbl[10];
	char end_lbl[10];

	format_axis_dur(e.duration_sec / 2U, e.duration_sec, mid_lbl, sizeof(mid_lbl));
	format_axis_dur(e.duration_sec, e.duration_sec, end_lbl, sizeof(end_lbl));
	ui_draw_text(gx, xly, "0", LPM_BLACK, LPM_WHITE, 1U);
	uint16_t mw = ui_text_width(mid_lbl, 1U);

	ui_draw_text((uint16_t)(gx + (gw - mw) / 2U), xly, mid_lbl, LPM_BLACK, LPM_WHITE, 1U);
	uint16_t ew = ui_text_width(end_lbl, 1U);

	ui_draw_text((uint16_t)(gx + gw - ew), xly, end_lbl, LPM_BLACK, LPM_WHITE, 1U);

	/* 4. 3-Column HR Stats Strip (`y = 115..150`): AVG | MIN | MAX */
	gfx_fill_rect(6U, 115U, 164U, 2U, LPM_BLACK);
	gfx_draw_vline(59U, 121U, 28U, LPM_BLACK);
	gfx_draw_vline(116U, 121U, 28U, LPM_BLACK);

	char avg_buf[8];
	char min_buf[8];
	char max_buf[8];

	if (e.avg_bpm > 0U) {
		snprintf(avg_buf, sizeof(avg_buf), "%u", (unsigned int)e.avg_bpm);
		snprintf(min_buf, sizeof(min_buf), "%u", (unsigned int)e.min_bpm);
		snprintf(max_buf, sizeof(max_buf), "%u", (unsigned int)e.max_bpm);
	} else {
		snprintf(avg_buf, sizeof(avg_buf), "--");
		snprintf(min_buf, sizeof(min_buf), "--");
		snprintf(max_buf, sizeof(max_buf), "--");
	}

	draw_col_label_1x(6U,   52U, 121U, "AVG", LPM_RED);
	draw_col_label_1x(60U,  55U, 121U, "MIN", LPM_BLUE);
	draw_col_label_1x(117U, 53U, 121U, "MAX", LPM_RED);

	draw_col_val_c2x(6U,   52U, 133U, avg_buf, LPM_BLACK);
	draw_col_val_c2x(60U,  55U, 133U, min_buf, LPM_BLACK);
	draw_col_val_c2x(117U, 53U, 133U, max_buf, (e.max_bpm > 0U) ? LPM_RED : LPM_BLACK);

	/* 5. Bottom Metadata Line (`y = 154..168`): Time Range + Session ID */
	gfx_fill_rect(6U, 154U, 164U, 1U, LPM_BLACK);

	char left_meta[20];
	char right_meta[12];

	if (e.start_utc_sec >= 1700000000LL) {
		struct watch_time_msg t0;
		struct watch_time_msg t1;

		time_mgr_utc_sec_to_local(e.start_utc_sec, &t0);
		time_mgr_utc_sec_to_local(e.start_utc_sec + (int64_t)e.duration_sec, &t1);
		snprintf(left_meta, sizeof(left_meta), "%02u:%02u-%02u:%02u",
			 (unsigned int)t0.hour, (unsigned int)t0.min,
			 (unsigned int)t1.hour, (unsigned int)t1.min);
	} else {
		snprintf(left_meta, sizeof(left_meta), "DUR %s", dur_buf);
	}
	snprintf(right_meta, sizeof(right_meta), "#%u", (unsigned int)e.session_id);

	ui_draw_text(8U, 160U, left_meta, LPM_BLUE, LPM_WHITE, 1U);
	uint16_t rmw = ui_text_width(right_meta, 1U);

	ui_draw_text((uint16_t)(168U - rmw), 160U, right_meta, LPM_BLACK, LPM_WHITE, 1U);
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

static void draw_connect_spinner(int16_t cx, int16_t cy, bool large,
				 uint8_t active_col, uint8_t trail_col, uint8_t dim_col)
{
	static const int8_t off_md[8][2] = {
		{  0, -9 }, {  6, -6 }, {  9,  0 }, {  6,  6 },
		{  0,  9 }, { -6,  6 }, { -9,  0 }, { -6, -6 },
	};
	static const int8_t off_lg[8][2] = {
		{   0, -12 }, {   8,  -8 }, {  12,   0 }, {   8,   8 },
		{   0,  12 }, {  -8,   8 }, { -12,   0 }, {  -8,  -8 },
	};
	uint8_t head = (uint8_t)((k_uptime_get() / 125LL) & 7U);

	for (uint8_t i = 0U; i < 8U; i++) {
		uint8_t age = (uint8_t)((head + 8U - i) & 7U);
		int16_t px = (int16_t)(cx + (large ? off_lg[i][0] : off_md[i][0]));
		int16_t py = (int16_t)(cy + (large ? off_lg[i][1] : off_md[i][1]));
		uint8_t col = (age == 0U) ? active_col :
			      (age <= 2U) ? trail_col :
					    dim_col;
		uint16_t sz = (age == 0U) ? 4U : (age <= 2U) ? 3U : 2U;
		int16_t ox = (int16_t)(px - (int16_t)(sz / 2U));
		int16_t oy = (int16_t)(py - (int16_t)(sz / 2U));

		if (ox >= 0 && oy >= 0 && ox < (int16_t)LPM_WIDTH && oy < (int16_t)LPM_HEIGHT) {
			gfx_fill_rect((uint16_t)ox, (uint16_t)oy, sz, sz, col);
		}
	}
}

static void draw_popup_option(uint16_t x, uint16_t y, uint16_t w, uint16_t h,
			      const char *label, bool selected, uint8_t bar_col)
{
	uint8_t bg = selected ? LPM_BLACK : LPM_WHITE;
	uint8_t fg = selected ? LPM_WHITE : LPM_BLACK;
	uint16_t tw = ui_text_width_compact2x(label);
	uint16_t tx = (tw < w) ? (uint16_t)(x + (w - tw) / 2U) : x;

	gfx_fill_chamfer_box(x, y, w, h, bg, LPM_BLACK);
	if (selected) {
		gfx_fill_rect((uint16_t)(x + 4U), (uint16_t)(y + 6U), 3U, 14U, bar_col);
	}
	ui_draw_text_compact2x(tx, (uint16_t)(y + 6U), label, fg, bg);
}

static void render_hr_connect_popup(void)
{
	const uint16_t px = 12U;
	const uint16_t py = 27U;
	const uint16_t pw = 152U;
	const uint16_t ph = 140U;

	gfx_fill_rect((uint16_t)(px + 3U), (uint16_t)(py + 3U), pw, ph, LPM_BLACK);
	gfx_fill_rect(px, py, pw, ph, LPM_WHITE);
	gfx_draw_rect(px, py, pw, ph, 2U, LPM_BLACK);

	/* Black header bar */
	gfx_fill_rect((uint16_t)(px + 2U), (uint16_t)(py + 2U),
		      (uint16_t)(pw - 4U), 24U, LPM_BLACK);

	char saved_name[HR_DEVICE_NAME_CAP];
	bool has_saved = hr_mgr_has_saved_sensor(saved_name, sizeof(saved_name));
	bool connecting = (sp_hr.state == WATCH_HR_STATE_CONNECTING);

	const char *hdr = connecting ? "CONNECTING HR" :
			  has_saved  ? "HR NOT FOUND"  :
				       "NO HR SENSOR";
	uint16_t hw = ui_text_width(hdr, 1U);

	ui_draw_text((uint16_t)(px + (pw - hw) / 2U), (uint16_t)(py + 10U),
		     hdr, LPM_YELLOW, LPM_BLACK, 1U);

	const uint16_t opt_x = (uint16_t)(px + 10U);
	const uint16_t opt_w = (uint16_t)(pw - 20U);
	const uint16_t opt_h = 26U;

	if (connecting) {
		draw_connect_spinner(88, 82, true, LPM_BLUE, LPM_CYAN, LPM_BLACK);
		if (has_saved) {
			char clip[23];

			snprintf(clip, sizeof(clip), "%.22s", saved_name);
			uint16_t nw = ui_text_width(clip, 1U);

			ui_draw_text((uint16_t)(px + (pw - nw) / 2U), 108U,
				     clip, LPM_BLACK, LPM_WHITE, 1U);
		}
		draw_popup_option(opt_x, 131U, opt_w, opt_h, "START NO HR", true, LPM_YELLOW);
		return;
	}

	if (has_saved) {
		char clip[23];

		snprintf(clip, sizeof(clip), "%.22s", saved_name);
		uint16_t nw = ui_text_width(clip, 1U);

		ui_draw_text((uint16_t)(px + (pw - nw) / 2U), 64U,
			     clip, LPM_BLUE, LPM_WHITE, 1U);

		draw_popup_option(opt_x, 86U,  opt_w, opt_h, "RETRY",
				  (hr_connect_cursor == 0U), LPM_YELLOW);
		draw_popup_option(opt_x, 120U, opt_w, opt_h, "START NO HR",
				  (hr_connect_cursor == 1U), LPM_YELLOW);
	} else {
		const char *hint = "PAIR IN SETTINGS";
		uint16_t hint_w = ui_text_width(hint, 1U);

		ui_draw_text((uint16_t)(px + (pw - hint_w) / 2U), 64U,
			     hint, LPM_BLUE, LPM_WHITE, 1U);

		draw_popup_option(opt_x, 86U,  opt_w, opt_h, "START NO HR",
				  (hr_connect_cursor == 0U), LPM_YELLOW);
		draw_popup_option(opt_x, 120U, opt_w, opt_h, "CANCEL",
				  (hr_connect_cursor == 1U), LPM_YELLOW);
	}
}

static void sports_on_render(enum watch_power_state pwr_state)
{
	ARG_UNUSED(pwr_state);

	if (view_mode == SPORTS_VIEW_HISTORY_BROWSE) {
		render_history_list(false);
		return;
	}
	if (view_mode == SPORTS_VIEW_HISTORY_SELECT) {
		render_history_list(true);
		return;
	}
	if (view_mode == SPORTS_VIEW_HISTORY_DETAIL) {
		render_history_detail();
		return;
	}

	sports_refresh_snapshots();

	struct sports_session_snapshot sess;

	sports_mgr_get_snapshot(&sess);
	if (sess.state == SPORTS_SESSION_IDLE &&
	    (overlay_mode == SPORTS_OVERLAY_PAUSE || overlay_mode == SPORTS_OVERLAY_DISCARD)) {
		overlay_mode = SPORTS_OVERLAY_NONE;
	}
	if (overlay_mode == SPORTS_OVERLAY_HR_CONNECT &&
	    sp_hr.state == WATCH_HR_STATE_CONNECTED &&
	    sess.state == SPORTS_SESSION_IDLE) {
		overlay_mode = SPORTS_OVERLAY_NONE;
		sports_mgr_start();
		feedback_mgr_chirp();
		sports_mgr_get_snapshot(&sess);
	}

	gfx_clear(LPM_WHITE);

	/* 1. Top Status Bar (`y = 0..23`) with live BPM-flashing heart when connected */
	ui_draw_status_bar(&sp_ble, &sp_pwr);

	/* 2. Hero Heart Rate (`y = 31..80`, `x = 5..102`): 50 px numerals or connecting spinner */
	const uint16_t hr_slot_x = 5U;
	const uint16_t hr_slot_w = 98U; /* Exact width of 3 big digits (30+4+30+4+30) */

	if (sp_hr.state == WATCH_HR_STATE_CONNECTING) {
		draw_connect_spinner(54, 46, false, LPM_BLUE, LPM_CYAN, LPM_BLACK);
		uint16_t cw = ui_text_width_compact2x("CONN");

		ui_draw_text_compact2x((uint16_t)(hr_slot_x + (hr_slot_w - cw) / 2U), 65U,
				       "CONN", LPM_BLUE, LPM_WHITE);
	} else {
		bool hr_valid = (sp_hr.state == WATCH_HR_STATE_CONNECTED && sp_hr.bpm > 0U);
		char bpm_str[8];

		if (hr_valid) {
			snprintf(bpm_str, sizeof(bpm_str), "%u", (unsigned int)sp_hr.bpm);
		} else {
			snprintf(bpm_str, sizeof(bpm_str), "--");
		}

		uint16_t num_w = ui_big_num_width(bpm_str);
		uint16_t hr_x0 = (num_w < hr_slot_w)
			? (uint16_t)(hr_slot_x + (hr_slot_w - num_w) / 2U)
			: hr_slot_x;

		ui_draw_big_num(hr_x0, 31U, bpm_str, hr_valid ? LPM_BLACK : LPM_RED);

		if (!hr_valid && hr_mgr_is_reconnecting()) {
			uint16_t rw = ui_text_width("RETRYING", 1U);

			ui_draw_text((uint16_t)(hr_slot_x + (hr_slot_w - rw) / 2U), 68U,
				     "RETRYING", LPM_BLUE, LPM_WHITE, 1U);
		}
	}

	/* 3. Large Action Pill (`x = 109..170, y = 31..80`) filling the right side */
	if (overlay_mode == SPORTS_OVERLAY_NONE) {
		const char *act_lbl = "START";
		uint8_t act_fill = LPM_GREEN;
		bool is_running = (sess.state == SPORTS_SESSION_RUNNING);

		if (is_running) {
			act_lbl = "PAUSE";
			act_fill = LPM_YELLOW;
		} else if (sess.state == SPORTS_SESSION_PAUSED) {
			act_lbl = "CONT";
			act_fill = LPM_GREEN;
		}

		const uint16_t act_x = 109U;
		const uint16_t act_y = 31U;
		const uint16_t act_w = 62U;
		const uint16_t act_h = 50U;
		uint16_t tw = ui_text_width_compact2x(act_lbl);
		uint16_t tx = (tw < act_w) ? (uint16_t)(act_x + (act_w - tw) / 2U) : act_x;

		gfx_fill_chamfer_box(act_x, act_y, act_w, act_h, act_fill, LPM_BLACK);
		if (is_running) {
			draw_pill_pause_icon((uint16_t)(act_x + 24U), (uint16_t)(act_y + 7U),
					     LPM_BLACK);
		} else {
			draw_pill_play_icon((uint16_t)(act_x + 26U), (uint16_t)(act_y + 7U),
					    LPM_BLACK);
		}
		ui_draw_text_compact2x(tx, (uint16_t)(act_y + 28U), act_lbl, LPM_BLACK, act_fill);
	}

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

	/* 6. Modal Overlays (Pause Popup / Discard Confirmation / HR Connect Pre-Start) */
	if (overlay_mode == SPORTS_OVERLAY_PAUSE) {
		render_pause_popup(sess.elapsed_sec);
	} else if (overlay_mode == SPORTS_OVERLAY_DISCARD) {
		render_discard_popup();
	} else if (overlay_mode == SPORTS_OVERLAY_HR_CONNECT) {
		render_hr_connect_popup();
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
