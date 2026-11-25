/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Interactive Watch Settings & Configuration Screen
 */

#include "app_mgr/watch_app.h"
#include "hal/lpm013m126a.h"
#include "managers/ble_mgr.h"
#include "managers/feedback_mgr.h"
#include "managers/power_mgr.h"
#include "managers/time_mgr.h"
#include "ui/fonts.h"
#include "ui/gfx.h"
#include "ui/status_bar.h"
#include "ui/world_map_bitmap.h"

#include <stdio.h>
#include <zephyr/sys/util.h>

#define SETTINGS_VISIBLE_ROWS 5U
#define SETTINGS_ROW_PITCH    29U
#define SETTINGS_ROW_HEIGHT   27U
#define SETTINGS_LIST_Y0      27U

enum settings_item_id {
	SET_ITEM_BLE      = 0,
	SET_ITEM_SOUND    = 1,
	SET_ITEM_LIGHT    = 2,
	SET_ITEM_LCD_SPI  = 3,
	SET_ITEM_TZ       = 4,
	SET_ITEM_POWEROFF = 5,
	SET_ITEM_REBOOT   = 6,
	SET_ITEM_COUNT    = 7,
};

enum settings_picker_mode {
	PICKER_NONE     = 0,
	PICKER_TZ       = 1,
	PICKER_POWEROFF = 2,
};

static uint8_t cursor_idx;
static uint8_t scroll_top;
static enum settings_picker_mode picker_mode;
static uint8_t picker_val;
static uint8_t picker_tz_idx;
static int16_t picker_tz_min;
static struct watch_ble_msg st_ble;
static struct watch_power_msg st_pwr;

static uint8_t find_tz_zone_index(int16_t offset_min)
{
	uint8_t best_idx = 14U; /* Default to LONDON (UTC+0) */
	int32_t best_diff = 99999;

	for (size_t i = 0U; i < ARRAY_SIZE(watch_tz_zones); i++) {
		int32_t d = (int32_t)watch_tz_zones[i].offset_min - (int32_t)offset_min;

		if (d < 0) {
			d = -d;
		}
		if (d < best_diff) {
			best_diff = d;
			best_idx = (uint8_t)i;
		}
	}
	return best_idx;
}

static void sync_scroll_window(void)
{
	if (cursor_idx < scroll_top) {
		scroll_top = cursor_idx;
	} else if (cursor_idx >= (uint8_t)(scroll_top + SETTINGS_VISIBLE_ROWS)) {
		scroll_top = (uint8_t)(cursor_idx - SETTINGS_VISIBLE_ROWS + 1U);
	}
	if (scroll_top + SETTINGS_VISIBLE_ROWS > (uint8_t)SET_ITEM_COUNT) {
		scroll_top = (uint8_t)(SET_ITEM_COUNT - SETTINGS_VISIBLE_ROWS);
	}
}

static void settings_refresh_snapshots(void)
{
	ble_mgr_get_snapshot(&st_ble);
	power_mgr_get_snapshot(&st_pwr);
}

static void settings_on_enter(void)
{
	picker_mode = PICKER_NONE;
	settings_refresh_snapshots();
	sync_scroll_window();
	power_mgr_request_immediate_publish();
}

static void settings_on_exit(void)
{
	picker_mode = PICKER_NONE;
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
	case SET_ITEM_LCD_SPI:
		feedback_mgr_click();
		(void)lpm_cycle_spi_speed();
		break;
	case SET_ITEM_TZ:
		feedback_mgr_click();
		picker_tz_min = time_mgr_get_tz_offset_min();
		picker_tz_idx = find_tz_zone_index(picker_tz_min);
		picker_tz_min = watch_tz_zones[picker_tz_idx].offset_min;
		picker_mode = PICKER_TZ;
		break;
	case SET_ITEM_POWEROFF:
		feedback_mgr_click();
		picker_val = 0U; /* Default to NO for safety */
		picker_mode = PICKER_POWEROFF;
		break;
	case SET_ITEM_REBOOT:
		feedback_mgr_click();
		power_mgr_reboot();
		break;
	default:
		break;
	}
}

static void step_tz_picker(int delta_idx)
{
	int count = (int)ARRAY_SIZE(watch_tz_zones);
	int next = ((int)picker_tz_idx + delta_idx) % count;

	if (next < 0) {
		next += count;
	}
	picker_tz_idx = (uint8_t)next;
	picker_tz_min = watch_tz_zones[picker_tz_idx].offset_min;
}

static bool settings_on_input(const struct watch_input_msg *input)
{
	if (input == NULL) {
		return false;
	}

	/* Power-Off Confirmation Popup captures all 4 buttons while open */
	if (picker_mode == PICKER_POWEROFF) {
		if (input->type == WATCH_INPUT_SHORT_PRESS) {
			if (input->button == WATCH_BTN_SW2_TOP_LEFT ||
			    input->button == WATCH_BTN_SW3_BOTTOM_LEFT) {
				feedback_mgr_click();
				picker_val = (picker_val == 0U) ? 1U : 0U; /* Toggle NO <-> YES */
				return true;
			}
			if (input->button == WATCH_BTN_SW1_TOP_RIGHT) {
				bool do_off = (picker_val != 0U);

				picker_mode = PICKER_NONE;
				if (do_off) {
					power_mgr_enter_ship_mode();
				} else {
					feedback_mgr_click();
				}
				return true;
			}
			if (input->button == WATCH_BTN_SW4_BOTTOM_RIGHT) {
				feedback_mgr_click();
				picker_mode = PICKER_NONE;
				return true;
			}
		}
		return true;
	}

	/* Display-Only Timezone World Map Picker (never alters internal UTC clock/logs) */
	if (picker_mode == PICKER_TZ) {
		if (input->button == WATCH_BTN_SW2_TOP_LEFT) {
			if (input->type != WATCH_INPUT_REPEAT) {
				feedback_mgr_click();
			}
			step_tz_picker(1);
			return true;
		}
		if (input->button == WATCH_BTN_SW3_BOTTOM_LEFT) {
			if (input->type != WATCH_INPUT_REPEAT) {
				feedback_mgr_click();
			}
			step_tz_picker(-1);
			return true;
		}
		if ((input->button == WATCH_BTN_SW1_TOP_RIGHT ||
		     input->button == WATCH_BTN_SW4_BOTTOM_RIGHT) &&
		    input->type == WATCH_INPUT_SHORT_PRESS) {
			(void)time_mgr_set_tz_offset_min(picker_tz_min);
			picker_mode = PICKER_NONE;
			feedback_mgr_chirp();
			return true;
		}
		return true;
	}

	if (input->type != WATCH_INPUT_SHORT_PRESS) {
		return false;
	}

	if (input->button == WATCH_BTN_SW2_TOP_LEFT) {
		feedback_mgr_click();
		cursor_idx = (cursor_idx == 0U)
			? (uint8_t)(SET_ITEM_COUNT - 1U)
			: (uint8_t)(cursor_idx - 1U);
		sync_scroll_window();
		return true;
	}

	if (input->button == WATCH_BTN_SW3_BOTTOM_LEFT) {
		feedback_mgr_click();
		cursor_idx = (uint8_t)((cursor_idx + 1U) % (uint8_t)SET_ITEM_COUNT);
		sync_scroll_window();
		return true;
	}

	if (input->button == WATCH_BTN_SW1_TOP_RIGHT) {
		activate_selected_item();
		return true;
	}

	return false;
}

static void format_tz_short(int16_t tz_min, bool include_utc_prefix, char *out, size_t cap)
{
	int abs_m = (tz_min < 0) ? -tz_min : tz_min;
	int hh = abs_m / 60;
	int mm = abs_m % 60;
	char sign = (tz_min < 0) ? '-' : '+';

	if (mm == 0) {
		if (include_utc_prefix) {
			snprintf(out, cap, "UTC%c%d", sign, hh);
		} else {
			snprintf(out, cap, "%c%d", sign, hh);
		}
	} else if (include_utc_prefix && hh < 10) {
		snprintf(out, cap, "UTC%c%d:%02d", sign, hh, mm);
	} else {
		snprintf(out, cap, "%c%d:%02d", sign, hh, mm);
	}
}

static void render_tz_world_map_picker(void)
{
	const struct watch_tz_zone *z = &watch_tz_zones[picker_tz_idx];

	gfx_clear(LPM_WHITE);

	/* 1. Top title bar (`y = 0..16`, black background, +6px top-left bezel inset) */
	gfx_fill_rect(0U, 0U, LPM_WIDTH, 17U, LPM_BLACK);
	ui_draw_text(12U, 5U, "TIMEZONE", LPM_WHITE, LPM_BLACK, 1U);

	char idx_buf[16];

	snprintf(idx_buf, sizeof(idx_buf), "%u/%u",
		 (unsigned int)(picker_tz_idx + 1U),
		 (unsigned int)ARRAY_SIZE(watch_tz_zones));
	ui_draw_text((uint16_t)(164U - ui_text_width(idx_buf, 1U)), 5U,
		     idx_buf, LPM_CYAN, LPM_BLACK, 1U);

	/*
	 * 2. Info Card Just Above the Map (`x = 8..167`, `y = 24..63`):
	 *    Line 1 (`y = 28`): Timezone Name in bold `compact2x`
	 *    Line 2 (`y = 46`): Preview Time `HH:MM` + `(UTC+X)` in brackets right above map
	 */
	gfx_fill_rect(8U, 24U, 160U, 40U, LPM_WHITE);
	gfx_draw_rect(8U, 24U, 160U, 40U, 1U, LPM_BLACK);

	/* Scroll arrows `<` and `>` flanking the timezone name */
	gfx_fill_rect(11U, 28U, 11U, 13U, LPM_YELLOW);
	ui_draw_text(14U, 31U, "<", LPM_BLACK, LPM_YELLOW, 1U);
	gfx_fill_rect(154U, 28U, 11U, 13U, LPM_YELLOW);
	ui_draw_text(157U, 31U, ">", LPM_BLACK, LPM_YELLOW, 1U);

	uint16_t name_w = ui_text_width_compact2x(z->name);
	uint16_t name_x = (name_w < LPM_WIDTH) ? (uint16_t)((LPM_WIDTH - name_w) / 2U) : 10U;

	ui_draw_text_compact2x(name_x, 28U, z->name, LPM_BLACK, LPM_WHITE);

	/* Compute preview local time `HH:MM` if this timezone were selected */
	struct watch_time_msg cur;

	time_mgr_get_now(&cur);
	int cur_tod = (int)cur.hour * 60 + (int)cur.min;
	int cur_tz = (int)time_mgr_get_tz_offset_min();
	int prev_tod = ((cur_tod + ((int)z->offset_min - cur_tz)) % 1440 + 1440) % 1440;

	char time_buf[12];
	char utc_inner[16];
	char bracket_buf[20];

	snprintf(time_buf, sizeof(time_buf), "%02d:%02d", prev_tod / 60, prev_tod % 60);
	format_tz_short(z->offset_min, true, utc_inner, sizeof(utc_inner));
	snprintf(bracket_buf, sizeof(bracket_buf), "(%s)", utc_inner);

	uint16_t time_w = ui_text_width_compact2x(time_buf);
	uint16_t brk_w = ui_text_width_compact2x(bracket_buf);
	uint16_t gap_w = 6U;
	uint16_t total_w = (uint16_t)(time_w + gap_w + brk_w);
	uint16_t line2_x = (total_w < LPM_WIDTH) ? (uint16_t)((LPM_WIDTH - total_w) / 2U) : 4U;

	ui_draw_text_compact2x(line2_x, 46U, time_buf, LPM_BLACK, LPM_WHITE);
	ui_draw_text_compact2x((uint16_t)(line2_x + time_w + gap_w), 46U,
			       bracket_buf, LPM_BLUE, LPM_WHITE);

	/*
	 * 3. World Map Box (`x = 8..167`, `y = 63..152`, 160x90 outer border,
	 *    156x86 inner map at `map_x0 = 10`, `map_y0 = 65`)
	 */
	const uint16_t map_x0 = 10U;
	const uint16_t map_y0 = 65U;

	gfx_draw_rect(8U, 63U, 160U, 90U, 2U, LPM_BLACK);

	int x_min = (((int)z->lon_min + 180) * ((int)WORLD_MAP_W - 1)) / 360;
	int x_max = (((int)z->lon_max + 180) * ((int)WORLD_MAP_W - 1)) / 360;
	int y_min = ((78 - (int)z->lat_max) * ((int)WORLD_MAP_H - 1)) / 136;
	int y_max = ((78 - (int)z->lat_min) * ((int)WORLD_MAP_H - 1)) / 136;

	if (x_min < 0) {
		x_min = 0;
	}
	if (x_max >= (int)WORLD_MAP_W) {
		x_max = (int)WORLD_MAP_W - 1;
	}
	if (y_min < 0) {
		y_min = 0;
	}
	if (y_max >= (int)WORLD_MAP_H) {
		y_max = (int)WORLD_MAP_H - 1;
	}

	const int eq_y = (78 * ((int)WORLD_MAP_H - 1)) / 136;       /* lat 0 deg -> y = 49 */
	const int pm_x = (180 * ((int)WORLD_MAP_W - 1)) / 360;      /* lon 0 deg -> x = 77 */

	for (int my = 0; my < (int)WORLD_MAP_H; my++) {
		const uint8_t *row_bits = world_map_156x86[my];
		bool in_lat = (my >= y_min && my <= y_max);

		for (int mx = 0; mx < (int)WORLD_MAP_W; mx++) {
			bool is_land = ((row_bits[mx >> 3] >> (7 - (mx & 7))) & 1U) != 0U;
			bool in_lon = (mx >= x_min && mx <= x_max);
			bool in_zone = in_lon && in_lat;
			uint8_t color;

			if (in_zone) {
				color = is_land ? LPM_RED : LPM_YELLOW;
			} else if (is_land) {
				color = LPM_BLACK;
			} else if (in_lon && ((my & 1) == 0)) {
				/* Vertical meridian guide when a sub-region zone is selected */
				color = LPM_YELLOW;
			} else if ((my == eq_y && ((mx & 3) == 0)) ||
				   (mx == pm_x && ((my & 3) == 0))) {
				color = LPM_CYAN;
			} else {
				color = LPM_WHITE;
			}

			lpm_fb_set_pixel((uint16_t)(map_x0 + (uint16_t)mx),
					 (uint16_t)(map_y0 + (uint16_t)my),
					 color);
		}
	}

	/* Reference city crosshair marker inside the highlighted timezone area */
	int cx = (((int)z->city_lon + 180) * ((int)WORLD_MAP_W - 1)) / 360;
	int cy = ((78 - (int)z->city_lat) * ((int)WORLD_MAP_H - 1)) / 136;

	if (cx >= 2 && cx < (int)WORLD_MAP_W - 2 && cy >= 2 && cy < (int)WORLD_MAP_H - 2) {
		uint16_t px = (uint16_t)(map_x0 + (uint16_t)cx);
		uint16_t py = (uint16_t)(map_y0 + (uint16_t)cy);

		gfx_fill_rect((uint16_t)(px - 1U), (uint16_t)(py - 1U), 3U, 3U, LPM_BLACK);
		lpm_fb_set_pixel(px, py, LPM_WHITE);
		lpm_fb_set_pixel((uint16_t)(px - 3U), py, LPM_BLACK);
		lpm_fb_set_pixel((uint16_t)(px + 3U), py, LPM_BLACK);
		lpm_fb_set_pixel(px, (uint16_t)(py - 3U), LPM_BLACK);
		lpm_fb_set_pixel(px, (uint16_t)(py + 3U), LPM_BLACK);
	}

	/* 4. Longitude scale ticks + active zone pointer under the map */
	for (uint16_t tick_i = 0U; tick_i <= 12U; tick_i++) {
		uint16_t tx = (uint16_t)(map_x0 + tick_i * 13U);

		if (tx >= map_x0 + WORLD_MAP_W) {
			tx = (uint16_t)(map_x0 + WORLD_MAP_W - 1U);
		}
		gfx_draw_vline(tx, 155U, (tick_i % 3U == 0U) ? 5U : 3U, LPM_BLACK);
	}

	uint16_t band_cx = (uint16_t)(map_x0 + (uint16_t)((x_min + x_max) / 2));

	gfx_fill_rect((uint16_t)(band_cx - 2U), 155U, 5U, 5U, LPM_RED);
}

static void format_row_strings(enum settings_item_id id,
			       char *label_out, size_t label_cap,
			       char *val_out, size_t val_cap,
			       uint8_t *badge_color_out)
{
	*badge_color_out = LPM_WHITE;

	switch (id) {
	case SET_ITEM_BLE:
		snprintf(label_out, label_cap, "BLE");
		snprintf(val_out, val_cap, "%s", ble_mgr_state_short_str(st_ble.state));
		if (st_ble.state == WATCH_BLE_STATE_CONNECTED) {
			*badge_color_out = LPM_GREEN;
		} else if (st_ble.state == WATCH_BLE_STATE_ADVERTISING) {
			*badge_color_out = LPM_YELLOW;
		} else if (st_ble.state == WATCH_BLE_STATE_ON) {
			*badge_color_out = LPM_CYAN;
		} else {
			*badge_color_out = LPM_RED;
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

		snprintf(label_out, label_cap, "LIGHT");
		snprintf(val_out, val_cap, "%s", feedback_mgr_light_level_str(lvl));
		*badge_color_out = LPM_CYAN;
		break;
	}

	case SET_ITEM_LCD_SPI: {
		uint8_t idx = lpm_get_spi_speed_idx();

		snprintf(label_out, label_cap, "LCD SPI");
		snprintf(val_out, val_cap, "%s", lpm_get_spi_speed_label(idx));
		if (idx == 0U) {
			*badge_color_out = LPM_GREEN;
		} else if (idx <= 3U) {
			*badge_color_out = LPM_YELLOW;
		} else {
			*badge_color_out = LPM_RED;
		}
		break;
	}

	case SET_ITEM_TZ:
		snprintf(label_out, label_cap, "TZ");
		format_tz_short(time_mgr_get_tz_offset_min(), true, val_out, val_cap);
		*badge_color_out = LPM_YELLOW;
		break;

	case SET_ITEM_POWEROFF:
		snprintf(label_out, label_cap, "POWER OFF");
		val_out[0] = '\0';
		break;

	case SET_ITEM_REBOOT:
	default:
		snprintf(label_out, label_cap, "REBOOT");
		val_out[0] = '\0';
		break;
	}
}

static void settings_on_render(enum watch_power_state pwr_state)
{
	ARG_UNUSED(pwr_state);
	power_mgr_get_snapshot(&st_pwr);
	sync_scroll_window();

	if (picker_mode == PICKER_TZ) {
		render_tz_world_map_picker();
		return;
	}

	gfx_clear(LPM_WHITE);

	/* Top status bar (`y = 0..23`) */
	ui_draw_status_bar(&st_ble, &st_pwr);

	/* Left-edge vertical scrollbar (unified style shared with Sensor Debug screens) */
	gfx_draw_scrollbar(2U, 28U, 144U, cursor_idx, (uint16_t)SET_ITEM_COUNT);

	/* 5 spacious 2x visible rows (`x = 9..173`, `y = 27..171`, 29 px pitch) */
	for (uint8_t slot = 0U; slot < SETTINGS_VISIBLE_ROWS; slot++) {
		uint8_t item_idx = (uint8_t)(scroll_top + slot);

		if (item_idx >= (uint8_t)SET_ITEM_COUNT) {
			break;
		}

		uint16_t ry = (uint16_t)(SETTINGS_LIST_Y0 + slot * SETTINGS_ROW_PITCH);
		bool sel = (item_idx == cursor_idx);

		char label[16];
		char val[16];
		uint8_t pill_color = LPM_WHITE;

		format_row_strings((enum settings_item_id)item_idx,
				   label, sizeof(label),
				   val, sizeof(val),
				   &pill_color);

		if (sel) {
			gfx_fill_chamfer_box(9U, ry, 165U, SETTINGS_ROW_HEIGHT,
					     LPM_BLACK, LPM_BLACK);
			/* High-contrast yellow vertical selection indicator bar on left */
			gfx_fill_rect(13U, (uint16_t)(ry + 6U), 3U, 15U, LPM_YELLOW);
			ui_draw_text_compact2x(20U, (uint16_t)(ry + 7U),
					       label, LPM_WHITE, LPM_BLACK);
		} else {
			ui_draw_text_compact2x(20U, (uint16_t)(ry + 7U),
					       label, LPM_BLACK, LPM_WHITE);
			if (slot + 1U < SETTINGS_VISIBLE_ROWS) {
				gfx_draw_hline(12U, (uint16_t)(ry + SETTINGS_ROW_HEIGHT + 1U),
					       159U, LPM_BLACK);
			}
		}

		if (val[0] != '\0') {
			uint16_t vw = ui_text_width_compact2x(val);
			uint16_t box_w = (uint16_t)(vw + 10U);
			uint16_t box_x = (uint16_t)(171U - box_w);

			gfx_fill_chamfer_box(box_x, (uint16_t)(ry + 3U), box_w, 21U,
					     pill_color, sel ? LPM_WHITE : LPM_BLACK);
			ui_draw_text_compact2x((uint16_t)(box_x + 5U), (uint16_t)(ry + 7U),
					       val, LPM_BLACK, pill_color);
		}
	}

	/* Modal Popup Overlay (Power Off YES/NO Confirmation) */
	if (picker_mode == PICKER_POWEROFF) {
		const uint16_t px = 18U;
		const uint16_t py = 32U;
		const uint16_t pw = 140U;
		const uint16_t ph = 110U;

		gfx_fill_rect((uint16_t)(px + 3U), (uint16_t)(py + 3U), pw, ph, LPM_BLACK);
		gfx_fill_rect(px, py, pw, ph, LPM_WHITE);
		gfx_draw_rect(px, py, pw, ph, 2U, LPM_BLACK);

		/* Black title header */
		gfx_fill_rect((uint16_t)(px + 2U), (uint16_t)(py + 2U),
			      (uint16_t)(pw - 4U), 24U, LPM_BLACK);
		const char *title = "POWER OFF?";
		uint16_t tw = ui_text_width_compact2x(title);

		ui_draw_text_compact2x((uint16_t)(px + (pw - tw) / 2U), (uint16_t)(py + 7U),
				       title, LPM_WHITE, LPM_BLACK);

		/* Vertically stacked monochrome YES / NO options with vertical selection bar */
		bool sel_yes = (picker_val != 0U);
		const uint16_t opt_x = (uint16_t)(px + 14U);
		const uint16_t opt_w = (uint16_t)(pw - 28U);
		const uint16_t opt_h = 26U;

		/* YES (top option) */
		uint16_t yes_y = (uint16_t)(py + 34U);
		uint8_t yes_bg = sel_yes ? LPM_BLACK : LPM_WHITE;
		uint8_t yes_fg = sel_yes ? LPM_WHITE : LPM_BLACK;
		uint16_t yes_tw = ui_text_width_compact2x("YES");

		gfx_fill_chamfer_box(opt_x, yes_y, opt_w, opt_h, yes_bg, LPM_BLACK);
		if (sel_yes) {
			gfx_fill_rect((uint16_t)(opt_x + 5U), (uint16_t)(yes_y + 6U),
				      3U, 14U, LPM_WHITE);
		}
		ui_draw_text_compact2x((uint16_t)(opt_x + (opt_w - yes_tw) / 2U),
				       (uint16_t)(yes_y + 6U), "YES", yes_fg, yes_bg);

		/* NO (bottom option) */
		uint16_t no_y = (uint16_t)(py + 66U);
		uint8_t no_bg = !sel_yes ? LPM_BLACK : LPM_WHITE;
		uint8_t no_fg = !sel_yes ? LPM_WHITE : LPM_BLACK;
		uint16_t no_tw = ui_text_width_compact2x("NO");

		gfx_fill_chamfer_box(opt_x, no_y, opt_w, opt_h, no_bg, LPM_BLACK);
		if (!sel_yes) {
			gfx_fill_rect((uint16_t)(opt_x + 5U), (uint16_t)(no_y + 6U),
				      3U, 14U, LPM_WHITE);
		}
		ui_draw_text_compact2x((uint16_t)(opt_x + (opt_w - no_tw) / 2U),
				       (uint16_t)(no_y + 6U), "NO", no_fg, no_bg);
	}
}

WATCH_APP_DEFINE(app_02_settings,
	.name = "Settings",
	.active_tick_ms = 0U, /* 0 Hz idle redraw — updates strictly on button/status event */
	.inactivity_timeout_ms = 30000U,
	.sensor_leases = WATCH_LEASE_NONE,
	.on_enter = settings_on_enter,
	.on_exit = settings_on_exit,
	.on_event = settings_on_event,
	.on_input = settings_on_input,
	.on_render = settings_on_render,
);
