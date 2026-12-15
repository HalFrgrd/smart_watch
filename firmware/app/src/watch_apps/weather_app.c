/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Two-Mode Weather Forecast & Dark Inky-Frame Rain Radar Screen
 *
 * Physical Button Controls:
 *   - SW_2 (Top-Left) short press     : Previous sub-mode (Stats <-> Radar)
 *   - SW_3 (Bottom-Left) short press  : Next sub-mode (Stats <-> Radar)
 *   - SW_1 (Top-Right) short press    : Toggle 24H / 60M view (Stats), or refresh (Radar/Empty)
 *   - SW_1 (Top-Right) long press     : Request live weather + radar refresh from phone
 *   - SW_4 (Bottom-Right) short press : Next Screen (global)
 */

#include "watch_apps/weather_app.h"
#include "app_mgr/watch_app.h"
#include "hal/lpm013m126a.h"
#include "managers/ble_mgr.h"
#include "managers/feedback_mgr.h"
#include "managers/time_mgr.h"
#include "ui/fonts.h"
#include "ui/gfx.h"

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

enum weather_summary_horizon {
	WEATHER_HORIZON_24H = 0,
	WEATHER_HORIZON_60M = 1,
};

#define WEATHER_SYNC_TIMEOUT_MS  25000LL
#define WEATHER_SPINNER_STEP_MS    125LL

static struct watch_ble_msg wt_ble;

/* Persisted across screen visits in RAM */
static uint8_t cur_mode = (uint8_t)WEATHER_MODE_STATS;
static uint8_t cur_horizon = (uint8_t)WEATHER_HORIZON_24H;
static bool wt_meta_valid;
static bool wt_radar_valid;
static bool wt_sync_requested;
static bool wt_radar_sync_pending;
static uint16_t wt_radar_next_row;
static uint8_t wt_radar_chunk_rows = 2U;
static int64_t wt_sync_req_ms;

static int16_t wt_temp_x10;
static int16_t wt_feels_x10;
static int16_t wt_hi_24h_x10;
static int16_t wt_lo_24h_x10;
static uint8_t wt_rain_24h_pct;
static uint16_t wt_wind_24h_kmh;
static int16_t wt_hi_60m_x10;
static int16_t wt_lo_60m_x10;
static uint8_t wt_rain_60m_pct;
static uint16_t wt_wind_60m_kmh;
static uint32_t wt_fetch_unix_s;
static int64_t wt_rx_uptime_ms;
static char wt_icon[24];
static char wt_place[28];
static char wt_summary_24h[112];
static char wt_summary_60m[96];

/* 176 x 176 @ 4 bpp = 15,488 bytes (full-screen dark radar) */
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
	wt_radar_sync_pending = false;
	wt_radar_next_row = 0U;
	wt_radar_chunk_rows = 2U;
	wt_icon[0] = '\0';
	wt_place[0] = '\0';
	wt_summary_24h[0] = '\0';
	wt_summary_60m[0] = '\0';
	memset(wt_radar_packed, 0x00, sizeof(wt_radar_packed));
}

static void request_weather_sync(void)
{
	wt_sync_requested = true;
	wt_radar_sync_pending = true;
	wt_radar_next_row = 0U;
	wt_radar_chunk_rows = 2U;
	wt_sync_req_ms = k_uptime_get();
	ble_mgr_send_weather_cmd("SYNC");
}

static bool is_sync_in_flight(bool radar_view)
{
	bool active = radar_view
		? (wt_sync_requested || wt_radar_sync_pending)
		: wt_sync_requested;

	if (!active) {
		return false;
	}

	int64_t elapsed = k_uptime_get() - wt_sync_req_ms;

	if (elapsed < 0 || elapsed >= WEATHER_SYNC_TIMEOUT_MS) {
		wt_sync_requested = false;
		wt_radar_sync_pending = false;
		return false;
	}
	return true;
}

static char current_spinner_char(void)
{
	static const char frames[4] = { '|', '/', '-', '\\' };
	int64_t elapsed = CLAMP(k_uptime_get() - wt_sync_req_ms, 0LL, WEATHER_SYNC_TIMEOUT_MS);

	return frames[(elapsed / WEATHER_SPINNER_STEP_MS) & 3LL];
}

bool weather_app_needs_anim(void)
{
	return is_sync_in_flight(cur_mode == (uint8_t)WEATHER_MODE_RADAR);
}

void weather_app_get_summary(struct watch_weather_summary *out)
{
	if (out == NULL) {
		return;
	}
	out->valid = wt_meta_valid;
	out->temp_x10 = wt_temp_x10;
	out->rain_24h_pct = wt_rain_24h_pct;
	out->rain_60m_pct = wt_rain_60m_pct;
	out->fetch_unix_s = wt_fetch_unix_s;
}

static bool parse_next_long(const char **p, char delim, long *out)
{
	char *endp = NULL;
	long v = strtol(*p, &endp, 10);

	if (endp == *p || *endp != delim) {
		return false;
	}
	*p = endp + 1;
	*out = v;
	return true;
}

void weather_app_handle_wire_meta(const char *payload)
{
	if (payload == NULL || payload[0] == '\0') {
		return;
	}

	/*
	 * Format:
	 *   temp_x10:feels_x10:hi24_x10:lo24_x10:rain24_pct:wind24_kmh:fetch_unix_s:
	 *   icon|place|summary_24h[|summary_60m[|hi60_x10:lo60_x10:rain60_pct:wind60_kmh]]
	 */
	const char *p = payload;
	long t10, f10, hi24, lo24, rain24, wind24;

	if (!parse_next_long(&p, ':', &t10) ||
	    !parse_next_long(&p, ':', &f10) ||
	    !parse_next_long(&p, ':', &hi24) ||
	    !parse_next_long(&p, ':', &lo24) ||
	    !parse_next_long(&p, ':', &rain24) ||
	    !parse_next_long(&p, ':', &wind24)) {
		return;
	}

	char *endp = NULL;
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
	const char *sep3 = strchr(sep2 + 1, '|');
	const char *sep4 = (sep3 != NULL) ? strchr(sep3 + 1, '|') : NULL;

	wt_temp_x10 = (int16_t)CLAMP(t10, -999, 999);
	wt_feels_x10 = (int16_t)CLAMP(f10, -999, 999);
	wt_hi_24h_x10 = (int16_t)CLAMP(hi24, -999, 999);
	wt_lo_24h_x10 = (int16_t)CLAMP(lo24, -999, 999);
	wt_rain_24h_pct = (uint8_t)CLAMP(rain24, 0, 100);
	wt_wind_24h_kmh = (uint16_t)CLAMP(wind24, 0, 999);
	wt_fetch_unix_s = (uint32_t)f_unix;
	wt_rx_uptime_ms = k_uptime_get();

	/* Default 60m stats to 24h values if optional 5th pipe field is absent */
	wt_hi_60m_x10 = wt_hi_24h_x10;
	wt_lo_60m_x10 = wt_lo_24h_x10;
	wt_rain_60m_pct = wt_rain_24h_pct;
	wt_wind_60m_kmh = wt_wind_24h_kmh;

	copy_clean_ascii(wt_icon, sizeof(wt_icon), p, (size_t)(sep1 - p));
	copy_clean_ascii(wt_place, sizeof(wt_place), sep1 + 1, (size_t)(sep2 - (sep1 + 1)));
	if (sep3 != NULL) {
		copy_clean_ascii(wt_summary_24h, sizeof(wt_summary_24h),
				 sep2 + 1, (size_t)(sep3 - (sep2 + 1)));
		if (sep4 != NULL) {
			copy_clean_ascii(wt_summary_60m, sizeof(wt_summary_60m),
					 sep3 + 1, (size_t)(sep4 - (sep3 + 1)));

			/* Parse optional 60m numeric stats: hi60_x10:lo60_x10:rain60_pct:wind60_kmh */
			const char *q = sep4 + 1;
			long hi60, lo60, r60;
			char *qend = NULL;

			if (parse_next_long(&q, ':', &hi60) &&
			    parse_next_long(&q, ':', &lo60) &&
			    parse_next_long(&q, ':', &r60)) {
				long w60 = strtol(q, &qend, 10);

				if (qend != q && (*qend == '\0' || *qend == '|')) {
					wt_hi_60m_x10 = (int16_t)CLAMP(hi60, -999, 999);
					wt_lo_60m_x10 = (int16_t)CLAMP(lo60, -999, 999);
					wt_rain_60m_pct = (uint8_t)CLAMP(r60, 0, 100);
					wt_wind_60m_kmh = (uint16_t)CLAMP(w60, 0, 999);
				}
			}
		} else {
			copy_clean_ascii(wt_summary_60m, sizeof(wt_summary_60m),
					 sep3 + 1, strlen(sep3 + 1));
		}
	} else {
		copy_clean_ascii(wt_summary_24h, sizeof(wt_summary_24h),
				 sep2 + 1, strlen(sep2 + 1));
		wt_summary_60m[0] = '\0';
	}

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

	if (start_row == 0U && !wt_radar_valid) {
		memset(wt_radar_packed, 0x00, sizeof(wt_radar_packed));
	}

	for (size_t r = 0U; r < rows; r++) {
		memcpy(wt_radar_packed[start_row + r],
		       &data[4U + r * WEATHER_RADAR_ROW_BYTES],
		       WEATHER_RADAR_ROW_BYTES);
	}

	wt_radar_valid = true;
	wt_radar_chunk_rows = (uint8_t)CLAMP(rows, 1U, 16U);

	if ((size_t)start_row + rows >= WEATHER_RADAR_H) {
		uint32_t now_s = time_mgr_get_unix_sec();

		wt_radar_next_row = WEATHER_RADAR_H;
		if (wt_fetch_unix_s > wt_radar_unix_s) {
			wt_radar_unix_s = wt_fetch_unix_s;
		} else if (now_s > 1700000000U) {
			wt_radar_unix_s = now_s;
		} else {
			wt_radar_unix_s = wt_fetch_unix_s;
		}
		wt_rx_uptime_ms = k_uptime_get();
		wt_sync_requested = false;
		wt_radar_sync_pending = false;
		return true;
	}

	wt_radar_next_row = (uint16_t)(start_row + rows);
	wt_radar_sync_pending = true;
	wt_sync_req_ms = k_uptime_get();
	return true;
}

void weather_app_load_demo_radar(const uint8_t *packed_4bpp, size_t len, uint32_t fetch_unix_s)
{
	if (packed_4bpp == NULL || len < sizeof(wt_radar_packed)) {
		return;
	}
	memcpy(wt_radar_packed, packed_4bpp, sizeof(wt_radar_packed));
	wt_radar_unix_s = fetch_unix_s;
	if (wt_rx_uptime_ms == 0) {
		wt_rx_uptime_ms = k_uptime_get();
	}
	wt_radar_valid = true;
	wt_radar_sync_pending = false;
	wt_radar_next_row = WEATHER_RADAR_H;
}

/* =========================================================================
 * Crisp 8-Color Geometric Weather Condition Icons (40x32 px)
 * ========================================================================= */
static void draw_filled_circle(int16_t cx, int16_t cy, int16_t r, uint8_t col)
{
	int32_t r2 = (int32_t)r * (int32_t)r;

	for (int16_t dy = -r; dy <= r; dy++) {
		int16_t py = (int16_t)(cy + dy);

		if (py < 0 || py >= (int16_t)LPM_HEIGHT) {
			continue;
		}
		int32_t dy2 = (int32_t)dy * (int32_t)dy;

		for (int16_t dx = -r; dx <= r; dx++) {
			if ((int32_t)dx * (int32_t)dx + dy2 <= r2) {
				int16_t px = (int16_t)(cx + dx);

				if (px >= 0 && px < (int16_t)LPM_WIDTH) {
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

static void draw_wrapped_summary(uint16_t x, uint16_t y_top, uint16_t y_bot,
				 uint16_t max_px, const char *text)
{
	if (text == NULL || text[0] == '\0') {
		return;
	}

	/* Prefer large compact2x (14 px cap + 4 px descender = 18 px) up to 3 lines; drop to 1x if > 3 lines */
	char c2x_lines[3][24];
	bool overflow = false;
	uint8_t n = wrap_lines_c2x(text, max_px, c2x_lines, 3U, &overflow);

	if (!overflow && n > 0U) {
		uint16_t pitch = 20U;
		uint16_t block_h = (uint16_t)((n - 1U) * pitch + 18U);
		uint16_t avail_h = (y_bot > y_top) ? (uint16_t)(y_bot - y_top) : 0U;
		uint16_t y0 = (avail_h > block_h)
			? (uint16_t)(y_top + (avail_h - block_h) / 2U)
			: y_top;

		for (uint8_t i = 0U; i < n; i++) {
			uint16_t lw = ui_text_width_compact2x(c2x_lines[i]);
			uint16_t lx = (max_px > lw) ? (uint16_t)(x + (max_px - lw) / 2U) : x;

			ui_draw_text_compact2x(lx, (uint16_t)(y0 + i * pitch),
					       c2x_lines[i], LPM_BLACK, LPM_WHITE);
		}
		return;
	}

	/* Very long summary (> 4 compact2x lines): wrap cleanly in crisp 1x font */
	char s1_lines[5][32];
	uint8_t s1_count = 0U;
	size_t max_chars = max_px / 6U;

	if (max_chars >= 31U) {
		max_chars = 31U;
	}

	const char *p = text;

	while (*p != '\0' && s1_count < 5U) {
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

	uint16_t block_h = (uint16_t)((s1_count > 0U) ? ((s1_count - 1U) * 11U + 9U) : 0U);
	uint16_t avail_h = (y_bot > y_top) ? (uint16_t)(y_bot - y_top) : 0U;
	uint16_t y0 = (avail_h > block_h) ? (uint16_t)(y_top + (avail_h - block_h) / 2U) : y_top;

	for (uint8_t i = 0U; i < s1_count; i++) {
		uint16_t lw = ui_text_width(s1_lines[i], 1U);
		uint16_t lx = (max_px > lw) ? (uint16_t)(x + (max_px - lw) / 2U) : x;

		ui_draw_text(lx, (uint16_t)(y0 + i * 11U),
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

static void format_weather_age(uint32_t ts_unix_s, char *dst, size_t cap,
			       uint8_t *out_col, bool detailed)
{
	uint8_t col = LPM_BLUE;

	if (is_sync_in_flight(!detailed)) {
		char sp = current_spinner_char();

		if (detailed) {
			snprintf(dst, cap, "Updating... %c", sp);
		} else {
			snprintf(dst, cap, "%c SYNC", sp);
		}
		if (out_col != NULL) {
			*out_col = detailed ? LPM_GREEN : LPM_CYAN;
		}
		return;
	}

	int64_t now_utc_s = time_mgr_get_utc_epoch_ms() / 1000LL;
	int64_t age_s = 0;

	if (ts_unix_s > 1700000000U && now_utc_s > 1700000000LL) {
		age_s = now_utc_s - (int64_t)ts_unix_s;
	} else {
		age_s = (k_uptime_get() - wt_rx_uptime_ms) / 1000LL;
	}
	if (age_s < 0) {
		age_s = 0;
	}

	if (age_s < 60) {
		snprintf(dst, cap, "%s", detailed ? "Updated just now" : "now");
	} else if (age_s < 3600) {
		unsigned int mins = (unsigned int)(age_s / 60LL);

		if (detailed) {
			snprintf(dst, cap, "Updated %um ago", mins);
		} else {
			snprintf(dst, cap, "%um ago", mins);
		}
	} else if (age_s < 86400) {
		unsigned int hrs = (unsigned int)(age_s / 3600LL);
		unsigned int mins = (unsigned int)((age_s % 3600LL) / 60LL);

		/* Turn red once stale beyond the 2-hour auto-update cadence */
		if (hrs >= 3U) {
			col = LPM_RED;
		}
		if (detailed) {
			if (hrs < 10U && mins > 0U) {
				snprintf(dst, cap, "Updated %uh %um ago", hrs, mins);
			} else {
				snprintf(dst, cap, "Updated %uh ago", hrs);
			}
		} else {
			snprintf(dst, cap, "%uh ago", hrs);
		}
	} else {
		unsigned int days = (unsigned int)CLAMP(age_s / 86400LL, 1, 99);

		col = LPM_RED;
		if (detailed) {
			snprintf(dst, cap, "Updated %ud ago", days);
		} else {
			snprintf(dst, cap, "%ud ago", days);
		}
	}

	if (out_col != NULL) {
		*out_col = col;
	}
}

/* =========================================================================
 * Mode 0: Full-Screen Weather Forecast Stats View (no top status banner)
 * ========================================================================= */
static void render_stats_view(void)
{
	gfx_clear(LPM_WHITE);

	if (!wt_meta_valid) {
		draw_weather_icon(68U, 30U, "partly-cloudy-day");
		ui_draw_text_centered(78U, "NO WEATHER DATA", LPM_BLACK, LPM_WHITE, 1U);
		if (wt_sync_requested && (k_uptime_get() - wt_sync_req_ms) < 8000LL) {
			ui_draw_text_centered(98U, "REQUESTING...", LPM_BLUE, LPM_WHITE, 1U);
		} else {
			ui_draw_text_centered(98U, "OPEN HASIO APP", LPM_BLACK, LPM_WHITE, 1U);
			ui_draw_text_centered(112U, "TOP-R TO REFRESH", LPM_BLUE, LPM_WHITE, 1U);
		}
		ui_draw_text_centered(150U, "BOT-L: RAIN RADAR", LPM_BLACK, LPM_WHITE, 1U);
		return;
	}

	/* 1. Location (`y = 6`), Horizon Pill (`SW_1` top-right), and Data Age (`y = 17`) */
	const bool is_60m = (cur_horizon == (uint8_t)WEATHER_HORIZON_60M);
	const char *hz_lbl = is_60m ? "60M" : "24H";
	uint8_t hz_bg = is_60m ? LPM_BLUE : LPM_BLACK;

	gfx_fill_rect(144U, 4U, 26U, 13U, hz_bg);
	ui_draw_text(149U, 7U, hz_lbl, LPM_WHITE, hz_bg, 1U);

	char place_clip[24];
	const char *place_src = (wt_place[0] != '\0') ? wt_place : "Local Weather";

	snprintf(place_clip, sizeof(place_clip), "%.22s", place_src);
	ui_draw_text(8U, 6U, place_clip, LPM_BLACK, LPM_WHITE, 1U);

	char age_buf[24];
	uint8_t age_col = LPM_BLUE;

	format_weather_age(wt_fetch_unix_s, age_buf, sizeof(age_buf), &age_col, true);
	ui_draw_text(8U, 17U, age_buf, age_col, LPM_WHITE, 1U);

	/* 2. Hero Temperature + Feels Like + Condition Icon (`y = 26..62`) */
	char temp_buf[10];

	format_temp_x10(temp_buf, sizeof(temp_buf), wt_temp_x10);
	ui_draw_text(8U, 30U, temp_buf, LPM_BLACK, LPM_WHITE, 3U);

	uint16_t tw = ui_text_width(temp_buf, 3U);
	uint16_t deg_x = (uint16_t)(8U + tw + 3U);

	draw_degree_ring(deg_x, 31U, LPM_BLACK);
	ui_draw_text((uint16_t)(deg_x + 7U), 31U, "C", LPM_BLACK, LPM_WHITE, 2U);

	char feels_buf[20];
	int feels_int = (int)round_x10_to_int(wt_feels_x10);

	snprintf(feels_buf, sizeof(feels_buf), "FEELS %dC", feels_int);
	ui_draw_text(8U, 55U, feels_buf, LPM_BLACK, LPM_WHITE, 1U);

	draw_weather_icon(126U, 26U, wt_icon);

	/* 3. Middle Band (`y = 67..135`): Large Plain-English Forecast Summary (24H or 60M) */
	gfx_fill_rect(6U, 66U, 164U, 1U, LPM_BLACK);
	const char *summary_txt;

	if (is_60m) {
		summary_txt = (wt_summary_60m[0] != '\0')
			? wt_summary_60m
			: ((wt_summary_24h[0] != '\0') ? wt_summary_24h : "No 60m summary.");
	} else {
		summary_txt = (wt_summary_24h[0] != '\0')
			? wt_summary_24h
			: ((wt_summary_60m[0] != '\0') ? wt_summary_60m : "No summary available.");
	}
	draw_wrapped_summary(6U, 69U, 134U, 164U, summary_txt);

	/* 4. Bottom Band (`y = 137..171`): Horizon-Scoped Weather Stats (`RAIN` | `HI/LO` | `KM/H`) */
	const uint8_t active_rain = is_60m ? wt_rain_60m_pct : wt_rain_24h_pct;
	const int16_t active_hi = is_60m ? wt_hi_60m_x10 : wt_hi_24h_x10;
	const int16_t active_lo = is_60m ? wt_lo_60m_x10 : wt_lo_24h_x10;
	const uint16_t active_wind = is_60m ? wt_wind_60m_kmh : wt_wind_24h_kmh;

	gfx_fill_rect(6U, 136U, 164U, 1U, LPM_BLACK);

	/* Vertical column separators */
	gfx_fill_rect(59U, 141U, 1U, 28U, LPM_BLACK);
	gfx_fill_rect(116U, 141U, 1U, 28U, LPM_BLACK);

	/* Column 1 (`x = 6..58`, w = 52): RAIN */
	uint16_t lw0 = ui_text_width("RAIN", 1U);

	ui_draw_text((uint16_t)(6U + (52U - lw0) / 2U), 141U, "RAIN", LPM_BLUE, LPM_WHITE, 1U);
	char rain_buf[8];

	snprintf(rain_buf, sizeof(rain_buf), "%u%%", (unsigned int)active_rain);
	uint16_t vw0 = ui_text_width_compact2x(rain_buf);
	uint16_t rx0 = (vw0 < 52U) ? (uint16_t)(6U + (52U - vw0) / 2U) : 6U;

	ui_draw_text_compact2x(rx0, 154U,
			       rain_buf,
			       (active_rain >= 40U) ? LPM_BLUE : LPM_BLACK, LPM_WHITE);

	/* Column 2 (`x = 60..115`, w = 55): HI/LO */
	uint16_t lw1 = ui_text_width("HI/LO", 1U);

	ui_draw_text((uint16_t)(60U + (55U - lw1) / 2U), 141U, "HI/LO", LPM_RED, LPM_WHITE, 1U);
	char hilo_buf[12];
	int hi_i = (int)round_x10_to_int(active_hi);
	int lo_i = (int)round_x10_to_int(active_lo);

	snprintf(hilo_buf, sizeof(hilo_buf), "%d/%d", hi_i, lo_i);
	uint16_t vw1 = ui_text_width_compact2x(hilo_buf);

	if (vw1 <= 55U) {
		ui_draw_text_compact2x((uint16_t)(60U + (55U - vw1) / 2U), 154U,
				       hilo_buf, LPM_BLACK, LPM_WHITE);
	} else {
		uint16_t sw1 = ui_text_width(hilo_buf, 1U);
		uint16_t hx1 = (sw1 < 55U) ? (uint16_t)(60U + (55U - sw1) / 2U) : 60U;

		ui_draw_text(hx1, 158U, hilo_buf, LPM_BLACK, LPM_WHITE, 1U);
	}

	/* Column 3 (`x = 117..170`, w = 53): WIND */
	uint16_t lw2 = ui_text_width("KM/H", 1U);

	ui_draw_text((uint16_t)(117U + (53U - lw2) / 2U), 141U, "KM/H", LPM_BLACK, LPM_WHITE, 1U);
	char wind_buf[8];

	snprintf(wind_buf, sizeof(wind_buf), "%u", (unsigned int)active_wind);
	uint16_t vw2 = ui_text_width_compact2x(wind_buf);
	uint16_t wx2 = (vw2 < 53U) ? (uint16_t)(117U + (53U - vw2) / 2U) : 117U;

	ui_draw_text_compact2x(wx2, 154U, wind_buf, LPM_BLACK, LPM_WHITE);
}

/* =========================================================================
 * Mode 1: Full-Screen 176x176 Dark Inky-Frame Rain Radar View
 * ========================================================================= */
static void render_radar_view(void)
{
	if (!wt_radar_valid) {
		gfx_clear(LPM_BLACK);
		ui_draw_text_centered(68U, "NO RAIN RADAR", LPM_WHITE, LPM_BLACK, 1U);
		if (is_sync_in_flight(true)) {
			char sync_lbl[20];

			snprintf(sync_lbl, sizeof(sync_lbl), "%c SYNCING...", current_spinner_char());
			ui_draw_text_centered(86U, sync_lbl, LPM_CYAN, LPM_BLACK, 1U);
		} else {
			ui_draw_text_centered(86U, "TOP-R: REFRESH", LPM_CYAN, LPM_BLACK, 1U);
			ui_draw_text_centered(102U, "BOT-L: STATS", LPM_WHITE, LPM_BLACK, 1U);
		}
		return;
	}

	/* Blit full-screen 176x176 packed 4bpp dark Inky-Frame radar */
	for (uint16_t y = 0U; y < WEATHER_RADAR_H; y++) {
		const uint8_t *row = wt_radar_packed[y];

		for (uint16_t xb = 0U; xb < WEATHER_RADAR_ROW_BYTES; xb++) {
			uint8_t byte = row[xb];

			lpm_fb_set_pixel((uint16_t)(xb * 2U), y, (uint8_t)(byte & 0x07U));
			lpm_fb_set_pixel((uint16_t)(xb * 2U + 1U), y, (uint8_t)((byte >> 4U) & 0x07U));
		}
	}

	/* While loading a new radar frame, highlight the next block to be loaded in white */
	if (is_sync_in_flight(true) && wt_radar_next_row < WEATHER_RADAR_H) {
		uint16_t blk_h = (wt_radar_chunk_rows > 0U) ? wt_radar_chunk_rows : 2U;

		if ((uint16_t)(wt_radar_next_row + blk_h) > WEATHER_RADAR_H) {
			blk_h = (uint16_t)(WEATHER_RADAR_H - wt_radar_next_row);
		}
		gfx_fill_rect(0U, wt_radar_next_row, WEATHER_RADAR_W, blk_h, LPM_WHITE);
	}

	/* Bottom-left Inky-Frame-style timestamp + data age/spinner pill bordering y = 175 */
	char age_short[14];
	char ts_buf[28];
	uint8_t age_col = LPM_BLUE;
	uint32_t ts_s = (wt_radar_unix_s > 0U) ? wt_radar_unix_s : wt_fetch_unix_s;

	format_weather_age(ts_s, age_short, sizeof(age_short), &age_col, false);

	if (ts_s > 1700000000U) {
		int64_t local_s = (int64_t)ts_s + (int64_t)time_mgr_get_tz_offset_min() * 60LL;
		int64_t day_s = local_s % 86400LL;

		if (day_s < 0) {
			day_s += 86400LL;
		}
		unsigned int hh = (unsigned int)(day_s / 3600LL);
		unsigned int mm = (unsigned int)((day_s % 3600LL) / 60LL);

		snprintf(ts_buf, sizeof(ts_buf), "%02u:%02u +30M (%s)", hh, mm, age_short);
	} else {
		snprintf(ts_buf, sizeof(ts_buf), "RADAR +30M (%s)", age_short);
	}

	uint16_t ts_w = ui_text_width(ts_buf, 1U);
	uint16_t pill_w = (uint16_t)(ts_w + 8U);
	uint16_t pill_x = (pill_w < LPM_WIDTH) ? (uint16_t)(LPM_WIDTH - pill_w) : 0U;
	uint8_t border_col = (age_col == LPM_RED)
		? LPM_RED
		: ((age_col == LPM_CYAN) ? LPM_CYAN : LPM_WHITE);

	gfx_fill_rect(pill_x, 163U, pill_w, 13U, LPM_BLACK);
	gfx_draw_rect(pill_x, 163U, pill_w, 13U, 1U, border_col);
	ui_draw_text((uint16_t)(pill_x + 4U), 166U, ts_buf, LPM_WHITE, LPM_BLACK, 1U);
}

/* =========================================================================
 * Watch App Lifecycle Hooks
 * ========================================================================= */
static void weather_on_enter(void)
{
	ble_mgr_get_snapshot(&wt_ble);

	/* If connected and no forecast yet, ask companion app to push weather immediately */
	if (wt_ble.state == WATCH_BLE_STATE_CONNECTED && (!wt_meta_valid || !wt_radar_valid)) {
		request_weather_sync();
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
		if (wt_ble.state == WATCH_BLE_STATE_CONNECTED &&
		    (!wt_meta_valid || !wt_radar_valid) && !wt_sync_requested) {
			request_weather_sync();
			return true;
		}
		return false;
	case WATCH_EVT_TIME:
		/* Refresh age counter every minute */
		return true;
	default:
		return false;
	}
}

static bool weather_on_input(const struct watch_input_msg *in)
{
	if (in == NULL) {
		return false;
	}

	/* SW_1 (Top-Right) long press: trigger live weather + radar refresh from phone */
	if (in->button == WATCH_BTN_SW1_TOP_RIGHT && in->type == WATCH_INPUT_LONG_PRESS) {
		request_weather_sync();
		feedback_mgr_click();
		return true;
	}

	if (in->type != WATCH_INPUT_SHORT_PRESS) {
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
		if (cur_mode == (uint8_t)WEATHER_MODE_STATS && wt_meta_valid) {
			/* Toggle between 24-hour and 60-min forecast summary + stats */
			cur_horizon = (cur_horizon == (uint8_t)WEATHER_HORIZON_24H)
				? (uint8_t)WEATHER_HORIZON_60M
				: (uint8_t)WEATHER_HORIZON_24H;
		} else {
			/* In Radar mode or empty state, tap SW_1 to request a live refresh */
			request_weather_sync();
		}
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
