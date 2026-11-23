/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Two-Mode Weather Forecast & Dark Inky-Frame Rain Radar Screen
 *
 * Physical Button Controls:
 *   - SW_2 (Top-Left) short press     : Previous sub-mode (Stats <-> Radar)
 *   - SW_3 (Bottom-Left) short press  : Next sub-mode (Stats <-> Radar)
 *   - SW_1 (Top-Right) short press    : Request live weather + radar refresh from phone
 *   - SW_4 (Bottom-Right) short press : Next Screen (global)
 */

#include "watch_apps/weather_app.h"
#include "app_mgr/watch_app.h"
#include "hal/lpm013m126a.h"
#include "managers/ble_mgr.h"
#include "managers/feedback_mgr.h"
#include "managers/power_mgr.h"
#include "managers/time_mgr.h"
#include "ui/fonts.h"
#include "ui/gfx.h"
#include "ui/status_bar.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/util.h>

enum weather_view_mode {
	WEATHER_MODE_STATS = 0,
	WEATHER_MODE_RADAR = 1,
	WEATHER_MODE_COUNT = 2,
};

static struct watch_ble_msg wt_ble;
static struct watch_power_msg wt_pwr;

/* Persisted across screen visits in RAM */
static uint8_t cur_mode = (uint8_t)WEATHER_MODE_STATS;
static bool wt_meta_valid;
static bool wt_radar_valid;
static bool wt_sync_requested;
static int64_t wt_sync_req_ms;

static int16_t wt_temp_x10;
static int16_t wt_feels_x10;
static int16_t wt_hi_x10;
static int16_t wt_lo_x10;
static uint8_t wt_rain_pct;
static uint16_t wt_wind_kmh;
static uint32_t wt_fetch_unix_s;
static int64_t wt_rx_uptime_ms;
static char wt_icon[24];
static char wt_place[28];
static char wt_summary[140];

/* 176 x 152 @ 4 bpp = 13,376 bytes (blits directly to y = 24..175 below status bar) */
static uint8_t wt_radar_packed[WEATHER_RADAR_H][WEATHER_RADAR_ROW_BYTES];
static uint32_t wt_radar_unix_s;

static void copy_clean_ascii(char *dst, size_t cap, const char *src, size_t len)
{
	if (dst == NULL || cap == 0U) {
		return;
	}
	size_t j = 0U;

	for (size_t i = 0U; i < len && src[i] != '\0' && (j + 1U) < cap; i++) {
		unsigned char c = (unsigned char)src[i];

		if (c == '\r' || c == '\n' || c == '\t') {
			c = ' ';
		}
		if (c >= 32U && c <= 126U) {
			dst[j++] = (char)c;
		}
	}
	dst[j] = '\0';
}

void weather_app_clear(void)
{
	wt_meta_valid = false;
	wt_radar_valid = false;
	wt_sync_requested = false;
	wt_icon[0] = '\0';
	wt_place[0] = '\0';
	wt_summary[0] = '\0';
	memset(wt_radar_packed, 0x00, sizeof(wt_radar_packed));
}

void weather_app_handle_wire_meta(const char *payload)
{
	if (payload == NULL || payload[0] == '\0') {
		return;
	}

	/* Format: temp_x10:feels_x10:hi_x10:lo_x10:rain_pct:wind_kmh:fetch_unix_s:icon|place|summary */
	const char *p = payload;
	char *endp = NULL;

	long t10 = strtol(p, &endp, 10);

	if (endp == p || *endp != ':') {
		return;
	}
	p = endp + 1;
	long f10 = strtol(p, &endp, 10);
	if (endp == p || *endp != ':') {
		return;
	}
	p = endp + 1;
	long hi10 = strtol(p, &endp, 10);
	if (endp == p || *endp != ':') {
		return;
	}
	p = endp + 1;
	long lo10 = strtol(p, &endp, 10);
	if (endp == p || *endp != ':') {
		return;
	}
	p = endp + 1;
	long rain = strtol(p, &endp, 10);
	if (endp == p || *endp != ':') {
		return;
	}
	p = endp + 1;
	long wind = strtol(p, &endp, 10);
	if (endp == p || *endp != ':') {
		return;
	}
	p = endp + 1;
	unsigned long f_unix = strtoul(p, &endp, 10);
	if (endp == p || *endp != ':') {
		return;
	}
	p = endp + 1;

	const char *sep1 = strchr(p, '|');
	const char *sep2 = (sep1 != NULL) ? strchr(sep1 + 1, '|') : NULL;

	if (sep1 == NULL || sep2 == NULL) {
		return;
	}

	wt_temp_x10 = (int16_t)CLAMP(t10, -999, 999);
	wt_feels_x10 = (int16_t)CLAMP(f10, -999, 999);
	wt_hi_x10 = (int16_t)CLAMP(hi10, -999, 999);
	wt_lo_x10 = (int16_t)CLAMP(lo10, -999, 999);
	wt_rain_pct = (uint8_t)CLAMP(rain, 0, 100);
	wt_wind_kmh = (uint16_t)CLAMP(wind, 0, 999);
	wt_fetch_unix_s = (uint32_t)f_unix;
	wt_rx_uptime_ms = k_uptime_get();

	copy_clean_ascii(wt_icon, sizeof(wt_icon), p, (size_t)(sep1 - p));
	copy_clean_ascii(wt_place, sizeof(wt_place), sep1 + 1, (size_t)(sep2 - (sep1 + 1)));
	copy_clean_ascii(wt_summary, sizeof(wt_summary), sep2 + 1, strlen(sep2 + 1));

	wt_meta_valid = true;
	wt_sync_requested = false;
}

bool weather_app_handle_radar_chunk(const uint8_t *data, size_t len)
{
	if (data == NULL || len < (4U + WEATHER_RADAR_ROW_BYTES)) {
		return false;
	}
	if (data[0] != 'R' || data[1] != 'A' || data[2] != 'D') {
		return false;
	}

	uint8_t start_row = data[3];
	size_t payload_bytes = len - 4U;
	size_t rows = payload_bytes / WEATHER_RADAR_ROW_BYTES;

	if (start_row >= WEATHER_RADAR_H || rows == 0U) {
		return false;
	}
	if ((size_t)start_row + rows > WEATHER_RADAR_H) {
		rows = WEATHER_RADAR_H - start_row;
	}

	for (size_t r = 0U; r < rows; r++) {
		memcpy(wt_radar_packed[start_row + r],
		       &data[4U + r * WEATHER_RADAR_ROW_BYTES],
		       WEATHER_RADAR_ROW_BYTES);
	}

	if ((size_t)start_row + rows >= WEATHER_RADAR_H) {
		wt_radar_valid = true;
		wt_radar_unix_s = wt_fetch_unix_s;
		wt_sync_requested = false;
		return true;
	}
	return false;
}

void weather_app_load_demo_radar(const uint8_t *packed_4bpp, size_t len, uint32_t fetch_unix_s)
{
	if (packed_4bpp == NULL || len < sizeof(wt_radar_packed)) {
		return;
	}
	memcpy(wt_radar_packed, packed_4bpp, sizeof(wt_radar_packed));
	wt_radar_unix_s = fetch_unix_s;
	wt_radar_valid = true;
}

/* =========================================================================
 * Crisp 8-Color Geometric Weather Condition Icons (40x32 px)
 * ========================================================================= */
static void draw_filled_circle(int16_t cx, int16_t cy, int16_t r, uint8_t col)
{
	int32_t r2 = (int32_t)r * (int32_t)r;

	for (int16_t dy = -r; dy <= r; dy++) {
		for (int16_t dx = -r; dx <= r; dx++) {
			if ((int32_t)dx * dx + (int32_t)dy * dy <= r2) {
				int16_t px = (int16_t)(cx + dx);
				int16_t py = (int16_t)(cy + dy);

				if (px >= 0 && px < (int16_t)LPM_WIDTH &&
				    py >= 0 && py < (int16_t)LPM_HEIGHT) {
					lpm_fb_set_pixel((uint16_t)px, (uint16_t)py, col);
				}
			}
		}
	}
}

static void draw_sun(int16_t cx, int16_t cy, int16_t r)
{
	/* Cardinal & diagonal rays */
	int16_t ray_in = (int16_t)(r + 2);
	int16_t ray_out = (int16_t)(r + 5);

	for (int16_t d = ray_in; d <= ray_out; d++) {
		lpm_fb_set_pixel((uint16_t)cx, (uint16_t)(cy - d), LPM_RED);
		lpm_fb_set_pixel((uint16_t)cx, (uint16_t)(cy + d), LPM_RED);
		lpm_fb_set_pixel((uint16_t)(cx - d), (uint16_t)cy, LPM_RED);
		lpm_fb_set_pixel((uint16_t)(cx + d), (uint16_t)cy, LPM_RED);
	}
	int16_t diag_in = (int16_t)((ray_in * 7) / 10);
	int16_t diag_out = (int16_t)((ray_out * 7) / 10);

	for (int16_t d = diag_in; d <= diag_out; d++) {
		lpm_fb_set_pixel((uint16_t)(cx - d), (uint16_t)(cy - d), LPM_RED);
		lpm_fb_set_pixel((uint16_t)(cx + d), (uint16_t)(cy - d), LPM_RED);
		lpm_fb_set_pixel((uint16_t)(cx - d), (uint16_t)(cy + d), LPM_RED);
		lpm_fb_set_pixel((uint16_t)(cx + d), (uint16_t)(cy + d), LPM_RED);
	}

	draw_filled_circle(cx, cy, (int16_t)(r + 1), LPM_BLACK);
	draw_filled_circle(cx, cy, r, LPM_YELLOW);
}

static void draw_moon(int16_t cx, int16_t cy, int16_t r)
{
	draw_filled_circle(cx, cy, (int16_t)(r + 1), LPM_BLACK);
	draw_filled_circle(cx, cy, r, LPM_YELLOW);
	/* Crescent cutout in paper-white */
	draw_filled_circle((int16_t)(cx + 4), (int16_t)(cy - 2), (int16_t)(r - 1), LPM_WHITE);
	/* Tiny sparkle stars */
	lpm_fb_set_pixel((uint16_t)(cx + r + 3), (uint16_t)(cy - r + 1), LPM_BLUE);
	lpm_fb_set_pixel((uint16_t)(cx + r + 4), (uint16_t)(cy - r + 1), LPM_BLUE);
	lpm_fb_set_pixel((uint16_t)(cx + r + 3), (uint16_t)(cy - r), LPM_BLUE);
	lpm_fb_set_pixel((uint16_t)(cx - r - 2), (uint16_t)(cy - r + 2), LPM_BLUE);
}

static void draw_cloud(int16_t x, int16_t y, uint8_t fill)
{
	/* Black outer silhouette */
	draw_filled_circle((int16_t)(x + 8),  (int16_t)(y + 12), 7, LPM_BLACK);
	draw_filled_circle((int16_t)(x + 17), (int16_t)(y + 8),  9, LPM_BLACK);
	draw_filled_circle((int16_t)(x + 26), (int16_t)(y + 12), 7, LPM_BLACK);
	gfx_fill_rect((uint16_t)(x + 8), (uint16_t)(y + 12), 19U, 8U, LPM_BLACK);

	/* Crisp inner fill */
	draw_filled_circle((int16_t)(x + 8),  (int16_t)(y + 12), 5, fill);
	draw_filled_circle((int16_t)(x + 17), (int16_t)(y + 8),  7, fill);
	draw_filled_circle((int16_t)(x + 26), (int16_t)(y + 12), 5, fill);
	gfx_fill_rect((uint16_t)(x + 8), (uint16_t)(y + 11), 19U, 7U, fill);
}

static void draw_weather_icon(uint16_t x, uint16_t y, const char *icon)
{
	if (icon == NULL || icon[0] == '\0') {
		draw_cloud((int16_t)x, (int16_t)(y + 6), LPM_CYAN);
		return;
	}

	if (strcmp(icon, "clear-day") == 0) {
		draw_sun((int16_t)(x + 18), (int16_t)(y + 16), 9);
	} else if (strcmp(icon, "clear-night") == 0) {
		draw_moon((int16_t)(x + 17), (int16_t)(y + 16), 9);
	} else if (strcmp(icon, "partly-cloudy-day") == 0) {
		draw_sun((int16_t)(x + 25), (int16_t)(y + 10), 6);
		draw_cloud((int16_t)x, (int16_t)(y + 10), LPM_WHITE);
	} else if (strcmp(icon, "partly-cloudy-night") == 0) {
		draw_moon((int16_t)(x + 25), (int16_t)(y + 10), 6);
		draw_cloud((int16_t)x, (int16_t)(y + 10), LPM_WHITE);
	} else if (strcmp(icon, "rain") == 0) {
		draw_cloud((int16_t)x, (int16_t)(y + 2), LPM_CYAN);
		/* 3 crisp angled raindrops */
		for (int i = 0; i < 3; i++) {
			int16_t rx = (int16_t)(x + 9 + i * 9);
			int16_t ry = (int16_t)(y + 24);

			lpm_fb_draw_line_thick(rx, ry, (int16_t)(rx - 2), (int16_t)(ry + 5),
					       LPM_BLUE);
		}
	} else if (strcmp(icon, "snow") == 0 || strcmp(icon, "sleet") == 0) {
		draw_cloud((int16_t)x, (int16_t)(y + 2), LPM_WHITE);
		for (int i = 0; i < 3; i++) {
			int16_t sx = (int16_t)(x + 9 + i * 9);
			int16_t sy = (int16_t)(y + 26);

			gfx_fill_rect((uint16_t)(sx - 1), (uint16_t)sy, 3U, 1U, LPM_BLUE);
			gfx_fill_rect((uint16_t)sx, (uint16_t)(sy - 1), 1U, 3U, LPM_BLUE);
		}
	} else if (strcmp(icon, "wind") == 0) {
		gfx_fill_rect((uint16_t)(x + 3), (uint16_t)(y + 9), 26U, 2U, LPM_BLUE);
		gfx_fill_rect((uint16_t)(x + 27), (uint16_t)(y + 6), 2U, 4U, LPM_BLUE);
		gfx_fill_rect((uint16_t)(x + 6), (uint16_t)(y + 16), 28U, 2U, LPM_BLACK);
		gfx_fill_rect((uint16_t)(x + 2), (uint16_t)(y + 23), 22U, 2U, LPM_CYAN);
		gfx_fill_rect((uint16_t)(x + 22), (uint16_t)(y + 23), 2U, 4U, LPM_CYAN);
	} else if (strcmp(icon, "fog") == 0) {
		draw_cloud((int16_t)x, (int16_t)(y + 2), LPM_WHITE);
		gfx_fill_rect((uint16_t)(x + 4), (uint16_t)(y + 24), 26U, 2U, LPM_BLACK);
		gfx_fill_rect((uint16_t)(x + 8), (uint16_t)(y + 28), 22U, 2U, LPM_CYAN);
	} else {
		/* Cloudy default */
		draw_cloud((int16_t)x, (int16_t)(y + 7), LPM_CYAN);
	}
}

/* Draw crisp 5x5 hollow degree symbol at (x, y) */
static void draw_degree_ring(uint16_t x, uint16_t y, uint8_t col)
{
	gfx_fill_rect((uint16_t)(x + 1U), y, 3U, 1U, col);
	gfx_fill_rect((uint16_t)(x + 1U), (uint16_t)(y + 4U), 3U, 1U, col);
	gfx_fill_rect(x, (uint16_t)(y + 1U), 1U, 3U, col);
	gfx_fill_rect((uint16_t)(x + 4U), (uint16_t)(y + 1U), 1U, 3U, col);
}

/* =========================================================================
 * Word-Wrapped Summary Renderer (compact2x if <= 3 lines, else crisp 1x)
 * ========================================================================= */
static uint16_t char_adv_c2x(char ch)
{
	return (ch == ':' || ch == '.' || ch == ' ') ? 6U : 11U;
}

static uint8_t wrap_lines_c2x(const char *text, uint16_t max_px,
			      char out[][24], uint8_t max_lines, bool *overflowed)
{
	uint8_t count = 0U;
	const char *p = text;

	*overflowed = false;
	while (*p != '\0') {
		while (*p == ' ') {
			p++;
		}
		if (*p == '\0') {
			break;
		}
		if (count >= max_lines) {
			*overflowed = true;
			break;
		}

		uint16_t w = 0U;
		size_t fit = 0U;
		size_t last_sp = 0U;

		while (p[fit] != '\0' && (fit + 1U) < 24U) {
			uint16_t adv = char_adv_c2x(p[fit]);

			if ((uint16_t)(w + adv - 1U) > max_px) {
				break;
			}
			if (p[fit] == ' ') {
				last_sp = fit;
			}
			w = (uint16_t)(w + adv);
			fit++;
		}

		size_t cut = fit;

		if (p[fit] != '\0' && p[fit] != ' ' && last_sp > 0U) {
			cut = last_sp;
		}
		if (cut == 0U) {
			cut = 1U;
		}
		memcpy(out[count], p, cut);
		out[count][cut] = '\0';
		count++;
		p += cut;
	}
	return count;
}

static void draw_wrapped_summary(uint16_t x, uint16_t y, uint16_t max_px, const char *text)
{
	if (text == NULL || text[0] == '\0') {
		return;
	}

	char c2x_lines[3][24];
	bool overflow = false;
	uint8_t n = wrap_lines_c2x(text, max_px, c2x_lines, 3U, &overflow);

	if (!overflow && n > 0U) {
		uint16_t block_h = (uint16_t)(n * 17U - 3U);
		uint16_t avail_h = (uint16_t)(172U - y);
		uint16_t y0 = (avail_h > block_h) ? (uint16_t)(y + (avail_h - block_h) / 2U) : y;

		for (uint8_t i = 0U; i < n; i++) {
			ui_draw_text_compact2x(x, (uint16_t)(y0 + i * 17U),
					       c2x_lines[i], LPM_BLACK, LPM_WHITE);
		}
		return;
	}

	/* Long summary (> 3 compact2x lines): wrap cleanly in crisp 1x font (up to 4 lines) */
	char s1_lines[4][32];
	uint8_t s1_count = 0U;
	size_t max_chars = max_px / 6U;

	if (max_chars >= 31U) {
		max_chars = 31U;
	}

	const char *p = text;

	while (*p != '\0' && s1_count < 4U) {
		while (*p == ' ') {
			p++;
		}
		if (*p == '\0') {
			break;
		}
		size_t fit = 0U;
		size_t last_sp = 0U;

		while (p[fit] != '\0' && fit < max_chars) {
			if (p[fit] == ' ') {
				last_sp = fit;
			}
			fit++;
		}
		size_t cut = fit;

		if (p[fit] != '\0' && p[fit] != ' ' && last_sp > 0U) {
			cut = last_sp;
		}
		if (cut == 0U) {
			cut = 1U;
		}
		memcpy(s1_lines[s1_count], p, cut);
		s1_lines[s1_count][cut] = '\0';
		s1_count++;
		p += cut;
	}

	uint16_t block_h = (uint16_t)(s1_count * 11U - 3U);
	uint16_t avail_h = (uint16_t)(172U - y);
	uint16_t y0 = (avail_h > block_h) ? (uint16_t)(y + (avail_h - block_h) / 2U) : y;

	for (uint8_t i = 0U; i < s1_count; i++) {
		ui_draw_text(x, (uint16_t)(y0 + i * 11U),
			     s1_lines[i], LPM_BLACK, LPM_WHITE, 1U);
	}
}

static void format_temp_x10(char *dst, size_t cap, int16_t t_x10)
{
	int neg = (t_x10 < 0);
	int av = neg ? -t_x10 : t_x10;

	if (av >= 100) {
		/* >= 10.0 or <= -10.0: show rounded integer or 1 decimal cleanly */
		int whole = (av + 5) / 10;

		snprintf(dst, cap, "%s%d", neg ? "-" : "", whole);
	} else {
		snprintf(dst, cap, "%s%d.%d", neg ? "-" : "", av / 10, av % 10);
	}
}

static int16_t round_x10_to_int(int16_t v)
{
	return (v >= 0) ? (int16_t)((v + 5) / 10) : (int16_t)((v - 5) / 10);
}

/* =========================================================================
 * Mode 0: Weather Forecast Stats View
 * ========================================================================= */
static void render_stats_view(void)
{
	gfx_clear(LPM_WHITE);
	ui_draw_status_bar(&wt_ble, &wt_pwr);
	gfx_draw_scrollbar(2U, 28U, 140U, (uint16_t)WEATHER_MODE_STATS, (uint16_t)WEATHER_MODE_COUNT);

	if (!wt_meta_valid) {
		draw_weather_icon(70U, 46U, "partly-cloudy-day");
		ui_draw_text_centered(92U, "NO WEATHER DATA", LPM_BLACK, LPM_WHITE, 1U);
		if (wt_sync_requested && (k_uptime_get() - wt_sync_req_ms) < 8000LL) {
			ui_draw_text_centered(110U, "REQUESTING...", LPM_BLUE, LPM_WHITE, 1U);
		} else {
			ui_draw_text_centered(110U, "OPEN HASIO APP", LPM_BLACK, LPM_WHITE, 1U);
			ui_draw_text_centered(124U, "TOP-R TO REFRESH", LPM_BLUE, LPM_WHITE, 1U);
		}
		ui_draw_text_centered(156U, "BOT-L: RAIN RADAR", LPM_BLACK, LPM_WHITE, 1U);
		return;
	}

	/* 1. Location + Freshness Age Row (`y = 28`) */
	char age_buf[12];
	uint8_t age_col = LPM_BLUE;

	if (wt_sync_requested && (k_uptime_get() - wt_sync_req_ms) < 8000LL) {
		snprintf(age_buf, sizeof(age_buf), "SYNC");
		age_col = LPM_GREEN;
	} else {
		int64_t now_utc_s = time_mgr_get_utc_epoch_ms() / 1000LL;
		int64_t age_s = 0;

		if (wt_fetch_unix_s > 0U && now_utc_s > (int64_t)wt_fetch_unix_s) {
			age_s = now_utc_s - (int64_t)wt_fetch_unix_s;
		} else {
			age_s = (k_uptime_get() - wt_rx_uptime_ms) / 1000LL;
		}
		if (age_s < 0) {
			age_s = 0;
		}

		if (age_s < 90) {
			snprintf(age_buf, sizeof(age_buf), "NOW");
		} else if (age_s < 3600) {
			snprintf(age_buf, sizeof(age_buf), "%um", (unsigned int)(age_s / 60));
		} else {
			unsigned int hrs = (unsigned int)CLAMP(age_s / 3600, 1, 99);

			snprintf(age_buf, sizeof(age_buf), "%uh", hrs);
			age_col = LPM_RED;
		}
	}

	uint16_t age_w = ui_text_width(age_buf, 1U);
	uint16_t age_x = (uint16_t)(170U - age_w);

	ui_draw_text(age_x, 28U, age_buf, age_col, LPM_WHITE, 1U);

	char place_clip[sizeof(wt_place)];
	const char *place_src = (wt_place[0] != '\0') ? wt_place : "LOCAL WEATHER";

	snprintf(place_clip, sizeof(place_clip), "%s", place_src);
	size_t max_place_chars = (age_x > 18U) ? ((age_x - 16U) / 6U) : 10U;

	if (strlen(place_clip) > max_place_chars) {
		place_clip[max_place_chars] = '\0';
	}
	ui_draw_text(12U, 28U, place_clip, LPM_BLACK, LPM_WHITE, 1U);

	/* 2. Hero Temperature + Feels Like + Condition Icon (`y = 38..72`) */
	char temp_buf[10];

	format_temp_x10(temp_buf, sizeof(temp_buf), wt_temp_x10);
	ui_draw_text(12U, 39U, temp_buf, LPM_BLACK, LPM_WHITE, 3U);

	uint16_t tw = ui_text_width(temp_buf, 3U);
	uint16_t deg_x = (uint16_t)(12U + tw + 3U);

	draw_degree_ring(deg_x, 40U, LPM_BLACK);
	ui_draw_text((uint16_t)(deg_x + 7U), 40U, "C", LPM_BLACK, LPM_WHITE, 2U);

	char feels_buf[20];
	int feels_int = (int)round_x10_to_int(wt_feels_x10);

	snprintf(feels_buf, sizeof(feels_buf), "FEELS %dC", feels_int);
	ui_draw_text(12U, 64U, feels_buf, LPM_BLACK, LPM_WHITE, 1U);

	draw_weather_icon(128U, 38U, wt_icon);

	/* 3. Middle 3-Column Metrics Band (`y = 75..112`) */
	gfx_fill_rect(10U, 75U, 160U, 1U, LPM_BLACK);

	/* Vertical column separators */
	gfx_fill_rect(61U, 79U, 1U, 30U, LPM_BLACK);
	gfx_fill_rect(117U, 79U, 1U, 30U, LPM_BLACK);

	/* Column 1 (`x = 10..60`, w = 50): RAIN */
	uint16_t lw0 = ui_text_width("RAIN", 1U);

	ui_draw_text((uint16_t)(10U + (50U - lw0) / 2U), 80U, "RAIN", LPM_BLUE, LPM_WHITE, 1U);
	char rain_buf[8];

	snprintf(rain_buf, sizeof(rain_buf), "%u%%", (unsigned int)wt_rain_pct);
	uint16_t vw0 = ui_text_width_compact2x(rain_buf);

	ui_draw_text_compact2x((uint16_t)(10U + (50U - vw0) / 2U), 93U,
			       rain_buf,
			       (wt_rain_pct >= 40U) ? LPM_BLUE : LPM_BLACK, LPM_WHITE);

	/* Column 2 (`x = 62..116`, w = 54): HI/LO */
	uint16_t lw1 = ui_text_width("HI/LO", 1U);

	ui_draw_text((uint16_t)(62U + (54U - lw1) / 2U), 80U, "HI/LO", LPM_RED, LPM_WHITE, 1U);
	char hilo_buf[12];
	int hi_i = (int)round_x10_to_int(wt_hi_x10);
	int lo_i = (int)round_x10_to_int(wt_lo_x10);

	snprintf(hilo_buf, sizeof(hilo_buf), "%d/%d", hi_i, lo_i);
	uint16_t vw1 = ui_text_width_compact2x(hilo_buf);

	if (vw1 <= 54U) {
		ui_draw_text_compact2x((uint16_t)(62U + (54U - vw1) / 2U), 93U,
				       hilo_buf, LPM_BLACK, LPM_WHITE);
	} else {
		uint16_t sw1 = ui_text_width(hilo_buf, 1U);

		ui_draw_text((uint16_t)(62U + (54U - sw1) / 2U), 97U,
			     hilo_buf, LPM_BLACK, LPM_WHITE, 1U);
	}

	/* Column 3 (`x = 118..170`, w = 52): WIND */
	uint16_t lw2 = ui_text_width("KM/H", 1U);

	ui_draw_text((uint16_t)(118U + (52U - lw2) / 2U), 80U, "KM/H", LPM_BLACK, LPM_WHITE, 1U);
	char wind_buf[8];

	snprintf(wind_buf, sizeof(wind_buf), "%u", (unsigned int)wt_wind_kmh);
	uint16_t vw2 = ui_text_width_compact2x(wind_buf);

	ui_draw_text_compact2x((uint16_t)(118U + (52U - vw2) / 2U), 93U,
			       wind_buf, LPM_BLACK, LPM_WHITE);

	/* 4. Bottom Plain-English Forecast Summary (`y = 113..174`) */
	gfx_fill_rect(10U, 113U, 160U, 1U, LPM_BLACK);
	draw_wrapped_summary(11U, 117U, 159U,
			     (wt_summary[0] != '\0') ? wt_summary : "No summary available.");
}

/* =========================================================================
 * Mode 1: Dark Inky-Frame Rain Radar View (`y = 24..175`, 176x152)
 * ========================================================================= */
static void draw_dark_left_scrollbar(void)
{
	/* High-contrast white scrollbar over dark radar (matches x=2..5, y=28..168) */
	gfx_fill_rect(1U, 27U, 6U, 142U, LPM_BLACK);
	gfx_draw_rect(2U, 28U, 4U, 140U, 1U, LPM_WHITE);
	/* Bottom half filled for page 2 of 2 */
	gfx_fill_rect(2U, 98U, 4U, 70U, LPM_WHITE);
}

static void render_radar_view(void)
{
	ui_draw_status_bar(&wt_ble, &wt_pwr);

	if (!wt_radar_valid) {
		gfx_fill_rect(0U, UI_STATUS_BAR_HEIGHT, LPM_WIDTH, WEATHER_RADAR_H, LPM_BLACK);
		draw_dark_left_scrollbar();
		ui_draw_text_centered(76U, "NO RAIN RADAR", LPM_WHITE, LPM_BLACK, 1U);
		if (wt_sync_requested && (k_uptime_get() - wt_sync_req_ms) < 8000LL) {
			ui_draw_text_centered(94U, "SYNCING...", LPM_CYAN, LPM_BLACK, 1U);
		} else {
			ui_draw_text_centered(94U, "TOP-R: REFRESH", LPM_CYAN, LPM_BLACK, 1U);
			ui_draw_text_centered(110U, "BOT-L: STATS", LPM_WHITE, LPM_BLACK, 1U);
		}
		return;
	}

	/* Blit full 176x152 packed 4bpp dark Inky-Frame radar directly below status bar */
	for (uint16_t y = 0U; y < WEATHER_RADAR_H; y++) {
		const uint8_t *row = wt_radar_packed[y];
		uint16_t dy = (uint16_t)(UI_STATUS_BAR_HEIGHT + y);

		for (uint16_t xb = 0U; xb < WEATHER_RADAR_ROW_BYTES; xb++) {
			uint8_t byte = row[xb];

			lpm_fb_set_pixel((uint16_t)(xb * 2U), dy, (uint8_t)(byte & 0x07U));
			lpm_fb_set_pixel((uint16_t)(xb * 2U + 1U), dy, (uint8_t)((byte >> 4U) & 0x07U));
		}
	}

	/* High-contrast vertical 2-page indicator on left edge */
	draw_dark_left_scrollbar();

	/* Bottom-left Inky-Frame-style timestamp pill ("HH:MM +30M") */
	char ts_buf[16];
	uint32_t ts_s = (wt_radar_unix_s > 0U) ? wt_radar_unix_s : wt_fetch_unix_s;

	if (ts_s > 1700000000U) {
		int64_t local_s = (int64_t)ts_s + (int64_t)time_mgr_get_tz_offset_min() * 60LL;
		int64_t day_s = local_s % 86400LL;

		if (day_s < 0) {
			day_s += 86400LL;
		}
		unsigned int hh = (unsigned int)(day_s / 3600LL);
		unsigned int mm = (unsigned int)((day_s % 3600LL) / 60LL);

		snprintf(ts_buf, sizeof(ts_buf), "%02u:%02u +30M", hh, mm);
	} else {
		snprintf(ts_buf, sizeof(ts_buf), "RADAR +30M");
	}

	uint16_t ts_w = ui_text_width(ts_buf, 1U);
	uint16_t pill_w = (uint16_t)(ts_w + 8U);

	gfx_fill_rect(10U, 159U, pill_w, 13U, LPM_BLACK);
	gfx_draw_rect(10U, 159U, pill_w, 13U, 1U, LPM_WHITE);
	ui_draw_text(14U, 162U, ts_buf, LPM_WHITE, LPM_BLACK, 1U);

	/* Bottom-right compact rain intensity legend bar (GREEN | CYAN | BLUE | YELLOW | RED) */
	static const uint8_t leg_cols[5] = {
		LPM_GREEN, LPM_CYAN, LPM_BLUE, LPM_YELLOW, LPM_RED,
	};
	const uint16_t lx = 132U;
	const uint16_t ly = 163U;

	gfx_fill_rect((uint16_t)(lx - 1U), (uint16_t)(ly - 1U), 37U, 7U, LPM_BLACK);
	gfx_draw_rect((uint16_t)(lx - 1U), (uint16_t)(ly - 1U), 37U, 7U, 1U, LPM_WHITE);
	for (uint16_t i = 0U; i < 5U; i++) {
		gfx_fill_rect((uint16_t)(lx + i * 7U), ly, 7U, 5U, leg_cols[i]);
	}
}

/* =========================================================================
 * Watch App Lifecycle Hooks
 * ========================================================================= */
static void weather_on_enter(void)
{
	ble_mgr_get_snapshot(&wt_ble);
	power_mgr_get_snapshot(&wt_pwr);
	power_mgr_request_immediate_publish();

	/* If connected and no forecast yet, ask companion app to push weather immediately */
	if (wt_ble.state == WATCH_BLE_STATE_CONNECTED && (!wt_meta_valid || !wt_radar_valid)) {
		wt_sync_requested = true;
		wt_sync_req_ms = k_uptime_get();
		ble_mgr_send_weather_cmd("SYNC");
	}
}

static bool weather_on_event(const struct watch_app_event *evt)
{
	if (evt == NULL) {
		return false;
	}
	switch (evt->kind) {
	case WATCH_EVT_BLE:
		wt_ble = evt->data->ble;
		return true;
	case WATCH_EVT_POWER:
		wt_pwr = evt->data->power;
		return true;
	case WATCH_EVT_TIME:
		return true;
	default:
		return false;
	}
}

static bool weather_on_input(const struct watch_input_msg *in)
{
	if (in == NULL || in->type != WATCH_INPUT_SHORT_PRESS) {
		return false;
	}

	if (in->button == WATCH_BTN_SW2_TOP_LEFT) {
		cur_mode = (cur_mode == 0U)
			? (uint8_t)(WEATHER_MODE_COUNT - 1U)
			: (uint8_t)(cur_mode - 1U);
		feedback_mgr_click();
		return true;
	}
	if (in->button == WATCH_BTN_SW3_BOTTOM_LEFT) {
		cur_mode = (uint8_t)((cur_mode + 1U) % (uint8_t)WEATHER_MODE_COUNT);
		feedback_mgr_click();
		return true;
	}
	if (in->button == WATCH_BTN_SW1_TOP_RIGHT) {
		wt_sync_requested = true;
		wt_sync_req_ms = k_uptime_get();
		ble_mgr_send_weather_cmd("SYNC");
		feedback_mgr_click();
		return true;
	}
	return false;
}

static void weather_on_render(enum watch_power_state pwr_state)
{
	ARG_UNUSED(pwr_state);
	if (cur_mode == (uint8_t)WEATHER_MODE_RADAR) {
		render_radar_view();
	} else {
		render_stats_view();
	}
}

/* Symbol `app_00b_weather` sorts immediately after `app_00_watchface` and before `app_01_cube_3d` */
WATCH_APP_DEFINE(app_00b_weather,
	.name = "Weather",
	.active_tick_ms = 0U, /* Strictly event-driven (BLE updates + minute ticks) */
	.inactivity_timeout_ms = 60000U,
	.sensor_leases = WATCH_LEASE_NONE,
	.on_enter = weather_on_enter,
	.on_exit = NULL,
	.on_event = weather_on_event,
	.on_input = weather_on_input,
	.on_render = weather_on_render,
);
