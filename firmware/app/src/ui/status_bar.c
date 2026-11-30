/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Reusable Top Status Bar (`y = 0..23`)
 */

#include "ui/status_bar.h"
#include "ui/gfx.h"
#include "ui/fonts.h"
#include "managers/feedback_mgr.h"
#include "managers/hr_mgr.h"
#include "managers/sports_mgr.h"
#include "managers/time_mgr.h"

#include <math.h>
#include <stdio.h>
#include <zephyr/sys/util.h>

static void draw_muted_speaker_icon(uint16_t x, uint16_t y)
{
	/* Speaker body (2x3) + flare cone (3 columns expanding to 9px tall) */
	gfx_fill_rect(x, (uint16_t)(y + 3U), 2U, 3U, LPM_BLACK);
	gfx_fill_rect((uint16_t)(x + 2U), (uint16_t)(y + 2U), 1U, 5U, LPM_BLACK);
	gfx_fill_rect((uint16_t)(x + 3U), (uint16_t)(y + 1U), 1U, 7U, LPM_BLACK);
	gfx_fill_rect((uint16_t)(x + 4U), y, 1U, 9U, LPM_BLACK);

	/* Crisp 5x5 diagonal mute 'X' on the right */
	for (uint16_t i = 0U; i < 5U; i++) {
		lpm_fb_set_pixel((uint16_t)(x + 6U + i), (uint16_t)(y + 2U + i), LPM_RED);
		lpm_fb_set_pixel((uint16_t)(x + 6U + i), (uint16_t)(y + 6U - i), LPM_RED);
	}
}

static void draw_quiet_moon_icon(uint16_t x, uint16_t y)
{
	/* Crisp 9x12 outlined crescent moon (matches status bar pill/battery style) */
	static const char rows[12][9] = {
		{ '.', '.', '.', 'K', 'K', 'K', 'K', 'K', 'K' },
		{ '.', '.', 'K', 'Y', 'Y', 'Y', 'K', '.', '.' },
		{ '.', 'K', 'Y', 'Y', 'Y', 'K', '.', '.', '.' },
		{ 'K', 'Y', 'Y', 'Y', 'K', '.', '.', '.', '.' },
		{ 'K', 'Y', 'Y', 'Y', 'K', '.', '.', '.', '.' },
		{ 'K', 'Y', 'Y', 'Y', 'K', '.', '.', '.', '.' },
		{ 'K', 'Y', 'Y', 'Y', 'K', '.', '.', '.', '.' },
		{ 'K', 'Y', 'Y', 'Y', 'K', '.', '.', '.', '.' },
		{ 'K', 'Y', 'Y', 'Y', 'K', '.', '.', '.', '.' },
		{ '.', 'K', 'Y', 'Y', 'Y', 'K', '.', '.', '.' },
		{ '.', '.', 'K', 'Y', 'Y', 'Y', 'K', '.', '.' },
		{ '.', '.', '.', 'K', 'K', 'K', 'K', 'K', 'K' },
	};

	for (uint16_t r = 0U; r < 12U; r++) {
		for (uint16_t c = 0U; c < 9U; c++) {
			char ch = rows[r][c];

			if (ch == 'K') {
				lpm_fb_set_pixel((uint16_t)(x + c), (uint16_t)(y + r), LPM_BLACK);
			} else if (ch == 'Y') {
				lpm_fb_set_pixel((uint16_t)(x + c), (uint16_t)(y + r), LPM_YELLOW);
			}
		}
	}
}

static void draw_hr_heart_icon(uint16_t x, uint16_t y, bool solid_beat)
{
	/* Crisp 11x10 heart: solid red with black outline on beat, hollow red outline off-beat */
	static const char heart_on[10][12] = {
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
	static const char heart_off[10][12] = {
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
	const char (*rows)[12] = solid_beat ? heart_on : heart_off;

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

static void draw_rec_heart_icon(uint16_t x, uint16_t y, bool solid_beat)
{
	/* Crisp 9x8 white beating heart inside the red REC status-bar box */
	static const char heart_on[8][10] = {
		".WW...WW.",
		"WWWW.WWWW",
		"WWWWWWWWW",
		"WWWWWWWWW",
		".WWWWWWW.",
		"..WWWWW..",
		"...WWW...",
		"....W....",
	};
	static const char heart_off[8][10] = {
		".WW...WW.",
		"W..W.W..W",
		"W...W...W",
		"W.......W",
		".W.....W.",
		"..W...W..",
		"...W.W...",
		"....W....",
	};
	const char (*rows)[10] = solid_beat ? heart_on : heart_off;

	for (uint16_t r = 0U; r < 8U; r++) {
		for (uint16_t c = 0U; c < 9U; c++) {
			if (rows[r][c] == 'W') {
				lpm_fb_set_pixel((uint16_t)(x + c), (uint16_t)(y + r), LPM_WHITE);
			}
		}
	}
}

void ui_draw_status_bar(const struct watch_ble_msg *ble,
			const struct watch_power_msg *pwr)
{
	/* Clear status bar band to Paper-White + 2px crisp black bottom rule */
	gfx_fill_rect(0U, 0U, LPM_WIDTH, UI_STATUS_BAR_HEIGHT, LPM_WHITE);
	gfx_fill_rect(0U, 22U, LPM_WIDTH, 2U, LPM_BLACK);

	/* 1. Left: BLE Status Pill (`BLE:OFF`, `BLE:ON`, `BLE:ADV`, `BLE:CON`) */
	uint8_t ble_fill = LPM_RED;
	const char *ble_label = "BLE:OFF";

	if (ble != NULL) {
		switch (ble->state) {
		case WATCH_BLE_STATE_CONNECTED:
			ble_fill = LPM_GREEN;
			ble_label = "BLE:CON";
			break;
		case WATCH_BLE_STATE_ADVERTISING:
			ble_fill = LPM_YELLOW;
			ble_label = "BLE:ADV";
			break;
		case WATCH_BLE_STATE_ON:
			ble_fill = LPM_CYAN;
			ble_label = "BLE:ON ";
			break;
		case WATCH_BLE_STATE_OFF:
		default:
			break;
		}
	}

	/* Inset +6 px (~0.78 mm) from left edge to clear ~0.6 mm top-left case corner */
	gfx_fill_chamfer_box(10U, 3U, 50U, 15U, ble_fill, LPM_BLACK);
	ui_draw_text(14U, 7U, ble_label, LPM_BLACK, ble_fill, 1U);

	/* 2. Right: Battery SoC % + 28x15 Battery Icon (computed first for center budget) */
	int soc_int = 50;
	bool charging = false;
	bool vbus_present = false;

	if (pwr != NULL) {
		soc_int = CLAMP((int)roundf(pwr->soc_pct), 0, 100);
		vbus_present = pwr->vbus_present;
		charging = vbus_present &&
			   (pwr->chg_state == WATCH_CHG_TRICKLE ||
			    pwr->chg_state == WATCH_CHG_CC ||
			    pwr->chg_state == WATCH_CHG_CV);
	}

	char bat_buf[8];

	snprintf(bat_buf, sizeof(bat_buf), "%d%%", soc_int);
	uint16_t bat_w = ui_text_width(bat_buf, 1U);
	uint16_t bat_x = (bat_w < 141U) ? (uint16_t)(141U - bat_w) : 98U;

	ui_draw_text(bat_x, 7U, bat_buf, LPM_BLACK, LPM_WHITE, 1U);
	gfx_draw_battery_icon(144U, 3U, soc_int, charging);

	/*
	 * 3. Center-Left (immediately right of BLE pill, `x = 63 .. bat_x - 2`):
	 *    - Recording workout: red box `REC [beating heart]` (or `REC` if no HR sensor)
	 *    - Not recording / paused with HR connected: standalone beating red heart
	 *    - Followed by USB trident + Muted Speaker / Quiet Moon while space remains
	 */
	uint16_t cx = 63U;
	uint16_t max_x = (bat_x > 2U) ? (uint16_t)(bat_x - 2U) : 63U;
	struct watch_hr_msg hr;

	hr_mgr_get_snapshot(&hr);
	bool hr_conn = (hr.state == WATCH_HR_STATE_CONNECTED);
	bool beat_on = hr_conn ? hr_mgr_get_heart_flash_phase(NULL) : false;
	bool recording = (sports_mgr_get_state() == SPORTS_SESSION_RUNNING);

	if (recording) {
		uint16_t rec_w = hr_conn ? 37U : 25U;

		if ((uint16_t)(cx + rec_w) <= max_x) {
			gfx_fill_chamfer_box(cx, 3U, rec_w, 15U, LPM_RED, LPM_BLACK);
			ui_draw_text((uint16_t)(cx + 4U), 7U, "REC", LPM_WHITE, LPM_RED, 1U);
			if (hr_conn) {
				draw_rec_heart_icon((uint16_t)(cx + 24U), 7U, beat_on);
			}
			cx = (uint16_t)(cx + rec_w + 3U);
		}
	} else if (hr_conn) {
		if ((uint16_t)(cx + 11U) <= max_x) {
			draw_hr_heart_icon(cx, 6U, beat_on);
			cx = (uint16_t)(cx + 14U);
		}
	}

	if (vbus_present && (uint16_t)(cx + 21U) <= max_x) {
		gfx_draw_usb_icon(cx, 5U, LPM_BLACK);
		cx = (uint16_t)(cx + 23U);
	}

	if (!feedback_mgr_get_sound_enabled()) {
		if ((uint16_t)(cx + 11U) <= max_x) {
			draw_muted_speaker_icon(cx, 6U);
		}
	} else if (feedback_mgr_is_quiet_hours_active()) {
		if ((uint16_t)(cx + 9U) <= max_x) {
			draw_quiet_moon_icon(cx, 5U);
		}
	}
}

void ui_draw_backlight_time_popup(void)
{
	if (!feedback_mgr_is_backlight_popup_on()) {
		return;
	}

	const int16_t cx = 160;
	const int16_t cy = 117;
	const int16_t r_outer = 13;
	const int16_t r_inner = 11;
	const int32_t ro2 = (int32_t)r_outer * (int32_t)r_outer;
	const int32_t ri2 = (int32_t)r_inner * (int32_t)r_inner;

	for (int16_t dy = -r_outer; dy <= r_outer; dy++) {
		int16_t py = (int16_t)(cy + dy);

		if (py < 0 || py >= (int16_t)LPM_HEIGHT) {
			continue;
		}
		int32_t dy2 = (int32_t)dy * (int32_t)dy;

		for (int16_t dx = -r_outer; dx <= r_outer; dx++) {
			int32_t d2 = (int32_t)dx * (int32_t)dx + dy2;

			if (d2 <= ro2) {
				int16_t px = (int16_t)(cx + dx);

				if (px >= 0 && px < (int16_t)LPM_WIDTH) {
					uint8_t col = (d2 <= ri2) ? LPM_WHITE : LPM_BLACK;

					lpm_fb_set_pixel((uint16_t)px, (uint16_t)py, col);
				}
			}
		}
	}

	struct watch_time_msg now;

	time_mgr_get_now(&now);

	char hh[3] = {
		(char)('0' + ((now.hour / 10U) % 10U)),
		(char)('0' + (now.hour % 10U)),
		'\0'
	};
	char mm[3] = {
		(char)('0' + ((now.min / 10U) % 10U)),
		(char)('0' + (now.min % 10U)),
		'\0'
	};

	/* Tightly cluster 5x7 digits (1 px horizontal & vertical gap) around (cx=160, cy=117) */
	ui_draw_text((uint16_t)(cx - 5), (uint16_t)(cy - 7), hh, LPM_BLACK, LPM_WHITE, 1U);
	ui_draw_text((uint16_t)(cx - 5), (uint16_t)(cy + 1), mm, LPM_BLACK, LPM_WHITE, 1U);
}
