/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Phone Media Controller & 8-Color Dithered Album Cover Art Screen
 *
 * Physical Button Controls:
 *   - SW_2 (Top-Left) short press     : Volume Up (+)
 *   - SW_3 (Bottom-Left) short press  : Volume Down (-)
 *   - SW_3 (Bottom-Left) long press   : Previous Track (|<<)
 *   - SW_1 (Top-Right) short press    : Play / Pause
 *   - SW_1 (Top-Right) long press     : Next Track (>>|)
 *   - SW_4 (Bottom-Right) short press : Next Screen
 */

#include "watch_apps/media_app.h"
#include "app_mgr/watch_app.h"
#include "hal/lpm013m126a.h"
#include "managers/ble_mgr.h"
#include "managers/feedback_mgr.h"
#include "ui/fonts.h"
#include "ui/gfx.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/util.h>

#define MEDIA_TITLE_CLIP_X0       6
#define MEDIA_TITLE_CLIP_X1     170
#define MEDIA_TITLE_VIEW_PX     164U
#define MEDIA_MARQUEE_SPEED_PXS  28
#define MEDIA_MARQUEE_PAUSE_MS 1200
#define MEDIA_MARQUEE_GAP_PX     36U

static struct watch_ble_msg md_ble;

static bool md_meta_valid;
static bool md_playing;
static uint8_t md_vol_pct;
static uint32_t md_pos_sec;
static uint32_t md_dur_sec;
static int64_t md_last_pos_ms;
static int64_t md_title_since_ms;
static char md_app[16];
static char md_title[64];
static char md_artist[32];

static uint8_t md_art_packed[MEDIA_ART_H][MEDIA_ART_ROW_BYTES];
static bool md_art_valid;

void media_app_clear_art(void)
{
	memset(md_art_packed, 0x77, sizeof(md_art_packed));
	md_art_valid = false;
}

void media_app_clear(void)
{
	md_meta_valid = false;
	md_playing = false;
	md_vol_pct = 0U;
	md_pos_sec = 0U;
	md_dur_sec = 0U;
	md_last_pos_ms = 0;
	md_app[0] = '\0';
	md_title[0] = '\0';
	md_artist[0] = '\0';
	media_app_clear_art();
}

static void set_art_px(uint16_t x, uint16_t y, uint8_t col)
{
	if (x >= MEDIA_ART_W || y >= MEDIA_ART_H) {
		return;
	}
	uint8_t *b = &md_art_packed[y][x >> 1U];

	if ((x & 1U) == 0U) {
		*b = (uint8_t)((*b & 0xF0U) | (col & 0x07U));
	} else {
		*b = (uint8_t)((*b & 0x0FU) | ((col & 0x07U) << 4U));
	}
}

/* Generate an 8-color Bayer-dithered synthwave sunset / vinyl album cover for default/sim preview */
static void generate_default_album_art(void)
{
	static const uint8_t bayer4[4][4] = {
		{  0U,  8U,  2U, 10U },
		{ 12U,  4U, 14U,  6U },
		{  3U, 11U,  1U,  9U },
		{ 15U,  7U, 13U,  5U },
	};

	for (uint16_t y = 0U; y < MEDIA_ART_H; y++) {
		for (uint16_t x = 0U; x < MEDIA_ART_W; x++) {
			int16_t dx = (int16_t)x - 36;
			int16_t dy = (int16_t)y - 34;
			int32_t r2 = (int32_t)dx * dx + (int32_t)dy * dy;
			uint8_t thr = bayer4[y & 3U][x & 3U];
			uint8_t col;

			if (y >= 48U) {
				/* Perspective synthwave grid floor (Magenta / Blue / Black) */
				bool grid_y = ((y - 48U) % 5U) == 0U;
				int16_t gx = (int16_t)x - 36;
				int16_t span = (int16_t)(y - 44U);
				bool grid_x = ((gx * 8) / span) % 3 == 0;

				if (grid_y || grid_x) {
					col = ((x + y) & 1U) ? LPM_CYAN : LPM_MAGENTA;
				} else {
					col = (thr < 5U) ? LPM_BLUE : LPM_BLACK;
				}
			} else if (r2 <= 21 * 21) {
				/* Dithered sun disc (Yellow -> Red gradient with scanline cutouts) */
				if (y >= 32U && ((y - 32U) % 4U) == 0U) {
					col = LPM_MAGENTA;
				} else {
					uint8_t sun_grad = (uint8_t)(((48U - y) * 16U) / 36U);

					col = (sun_grad > thr) ? LPM_YELLOW : LPM_RED;
				}
			} else {
				/* Sky gradient (Black -> Blue -> Magenta) */
				uint8_t sky = (uint8_t)((y * 16U) / 48U);

				if (y < 20U) {
					col = (sky > thr) ? LPM_BLUE : LPM_BLACK;
				} else {
					col = ((sky - 6U) > thr) ? LPM_MAGENTA : LPM_BLUE;
				}
			}
			set_art_px(x, y, col);
		}
	}
	md_art_valid = true;
}

void media_app_load_demo_state(void)
{
	md_meta_valid = true;
	md_playing = true;
	md_vol_pct = 73U;
	md_pos_sec = 102U;
	md_dur_sec = 248U;
	md_last_pos_ms = k_uptime_get();
	md_title_since_ms = md_last_pos_ms;
	snprintf(md_app, sizeof(md_app), "Spotify");
	snprintf(md_title, sizeof(md_title), "Get Lucky");
	snprintf(md_artist, sizeof(md_artist), "Daft Punk");
	generate_default_album_art();
}

static void copy_clean_str(char *dst, size_t cap, const char *src, size_t len)
{
	size_t j = 0U;

	for (size_t i = 0U; i < len && src[i] != '\0' && j + 1U < cap; i++) {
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

static bool parse_next_u32_clamped(const char **p, uint32_t max_val, uint32_t *out)
{
	char *endp = NULL;
	long v = strtol(*p, &endp, 10);

	if (endp == *p || *endp != ':') {
		return false;
	}
	*p = endp + 1;
	if (v <= 0L) {
		*out = 0U;
	} else if ((unsigned long)v > (unsigned long)max_val) {
		*out = max_val;
	} else {
		*out = (uint32_t)v;
	}
	return true;
}

void media_app_handle_wire_meta(const char *payload)
{
	if (payload == NULL || payload[0] == '\0') {
		return;
	}

	/* Format: "<play 0|1>:<vol 0..100>:<pos_s>:<dur_s>:<app>|<title>|<artist>" */
	const char *p = payload;
	uint32_t play_v, vol_v, pos_v, dur_v;

	if (!parse_next_u32_clamped(&p, 1U, &play_v) ||
	    !parse_next_u32_clamped(&p, 100U, &vol_v) ||
	    !parse_next_u32_clamped(&p, 359999U, &pos_v) ||
	    !parse_next_u32_clamped(&p, 359999U, &dur_v)) {
		return;
	}

	const char *rest = p;
	const char *s1 = strchr(rest, '|');

	char new_app[sizeof(md_app)] = "";
	char new_title[sizeof(md_title)] = "";
	char new_artist[sizeof(md_artist)] = "";

	if (s1 != NULL) {
		copy_clean_str(new_app, sizeof(new_app), rest, (size_t)(s1 - rest));
		const char *r2 = s1 + 1;
		const char *s2 = strchr(r2, '|');

		if (s2 != NULL) {
			copy_clean_str(new_title, sizeof(new_title), r2, (size_t)(s2 - r2));
			copy_clean_str(new_artist, sizeof(new_artist), s2 + 1, strlen(s2 + 1));
		} else {
			copy_clean_str(new_title, sizeof(new_title), r2, strlen(r2));
		}
	}

	if (new_title[0] == '\0' && new_app[0] == '\0') {
		media_app_clear();
		return;
	}

	/* If the track changed, clear old album art and reset marquee timer */
	if (!md_meta_valid ||
	    strcmp(md_title, new_title) != 0 ||
	    strcmp(md_artist, new_artist) != 0) {
		media_app_clear_art();
		md_title_since_ms = k_uptime_get();
	}

	snprintf(md_app, sizeof(md_app), "%s", new_app);
	snprintf(md_title, sizeof(md_title), "%s", new_title);
	snprintf(md_artist, sizeof(md_artist), "%s", new_artist);
	md_playing = (play_v != 0U);
	md_vol_pct = (uint8_t)vol_v;
	md_pos_sec = pos_v;
	md_dur_sec = dur_v;
	md_last_pos_ms = k_uptime_get();
	md_meta_valid = true;
}

void media_app_handle_art_chunk(const uint8_t *data, size_t len)
{
	/* Packet format: 'A','R','T', start_row (1 byte), followed by N * 36 packed bytes */
	if (data == NULL || len < (4U + MEDIA_ART_ROW_BYTES)) {
		return;
	}
	if (data[0] != 'A' || data[1] != 'R' || data[2] != 'T') {
		return;
	}
	uint8_t start_row = data[3];

	if (start_row >= MEDIA_ART_H) {
		return;
	}
	const uint8_t *src = data + 4;
	size_t rem = len - 4U;

	while (rem >= MEDIA_ART_ROW_BYTES && start_row < MEDIA_ART_H) {
		memcpy(md_art_packed[start_row], src, MEDIA_ART_ROW_BYTES);
		src += MEDIA_ART_ROW_BYTES;
		rem -= MEDIA_ART_ROW_BYTES;
		start_row++;
	}
	md_art_valid = true;
}

static void media_on_enter(void)
{
	ble_mgr_get_snapshot(&md_ble);
#if defined(CONFIG_BT)
	if (md_ble.state != WATCH_BLE_STATE_CONNECTED) {
		media_app_clear();
		return;
	}
#endif
	md_last_pos_ms = k_uptime_get();
	md_title_since_ms = md_last_pos_ms;
	ble_mgr_send_media_cmd("SYNC");
}

static bool media_on_event(const struct watch_app_event *evt)
{
	switch (evt->kind) {
	case WATCH_EVT_BLE:
		md_ble = evt->data->ble;
		if (md_ble.state != WATCH_BLE_STATE_CONNECTED) {
			media_app_clear();
		} else {
			ble_mgr_send_media_cmd("SYNC");
		}
		return true;
	case WATCH_EVT_TIME:
		return true;
	default:
		return false;
	}
}

static bool media_on_input(const struct watch_input_msg *in)
{
	if (in == NULL) {
		return false;
	}

	/* Top-Right (SW_1) short press: Play / Pause */
	if (in->button == WATCH_BTN_SW1_TOP_RIGHT &&
	    in->type == WATCH_INPUT_SHORT_PRESS) {
		feedback_mgr_click();
		if (md_meta_valid) {
			md_playing = !md_playing;
			md_last_pos_ms = k_uptime_get();
		}
		ble_mgr_send_media_cmd("PLAY_PAUSE");
		return true;
	}

	/* Top-Right (SW_1) long press: Next Track (>>|) */
	if (in->button == WATCH_BTN_SW1_TOP_RIGHT &&
	    in->type == WATCH_INPUT_LONG_PRESS) {
		feedback_mgr_chirp();
		if (md_meta_valid) {
			md_pos_sec = 0U;
			md_last_pos_ms = k_uptime_get();
		}
		ble_mgr_send_media_cmd("NEXT");
		return true;
	}

	/* Top-Left (SW_2) short press: Volume Up (+) */
	if (in->button == WATCH_BTN_SW2_TOP_LEFT &&
	    in->type == WATCH_INPUT_SHORT_PRESS) {
		feedback_mgr_click();
		if (md_meta_valid) {
			md_vol_pct = (uint8_t)MIN(100U, (unsigned int)md_vol_pct + 7U);
		}
		ble_mgr_send_media_cmd("VOL_UP");
		return true;
	}

	/* Bottom-Left (SW_3) short press: Volume Down (-) */
	if (in->button == WATCH_BTN_SW3_BOTTOM_LEFT &&
	    in->type == WATCH_INPUT_SHORT_PRESS) {
		feedback_mgr_click();
		if (md_meta_valid) {
			md_vol_pct = (md_vol_pct >= 7U) ? (uint8_t)(md_vol_pct - 7U) : 0U;
		}
		ble_mgr_send_media_cmd("VOL_DOWN");
		return true;
	}

	/* Bottom-Left (SW_3) long press: Previous Track (|<<) */
	if (in->button == WATCH_BTN_SW3_BOTTOM_LEFT &&
	    in->type == WATCH_INPUT_LONG_PRESS) {
		feedback_mgr_chirp();
		if (md_meta_valid) {
			md_pos_sec = 0U;
			md_last_pos_ms = k_uptime_get();
		}
		ble_mgr_send_media_cmd("PREV");
		return true;
	}

	return false;
}

static void draw_play_badge(uint16_t x, uint16_t y, bool playing)
{
	/* Show the action pressing SW_1 will perform: pause pill while playing, play pill while paused */
	uint8_t bg = playing ? LPM_YELLOW : LPM_GREEN;

	gfx_fill_chamfer_box(x, y, 18U, 15U, bg, LPM_BLACK);
	if (playing) {
		gfx_fill_rect((uint16_t)(x + 6U), (uint16_t)(y + 4U), 2U, 7U, LPM_BLACK);
		gfx_fill_rect((uint16_t)(x + 10U), (uint16_t)(y + 4U), 2U, 7U, LPM_BLACK);
	} else {
		for (uint16_t dy = 0U; dy < 7U; dy++) {
			uint16_t len = (dy <= 3U) ? (uint16_t)(dy + 1U) : (uint16_t)(7U - dy);

			gfx_draw_hline((uint16_t)(x + 7U), (uint16_t)(y + 4U + dy), len, LPM_BLACK);
		}
	}
}

bool media_app_needs_anim(void)
{
	if (!md_meta_valid || md_title[0] == '\0') {
		return false;
	}
	return ui_text_width_compact2x(md_title) > MEDIA_TITLE_VIEW_PX;
}

static void draw_text_compact2x_clipped(int16_t x, uint16_t y,
					int16_t clip_x0, int16_t clip_x1,
					const char *str, uint8_t fg, uint8_t bg)
{
	int16_t cx = x;

	while (*str != '\0') {
		cx = (int16_t)(cx + (int16_t)lpm_fb_draw_char_compact2x_clipped(
			cx, y, clip_x0, clip_x1, *str++, fg, bg));
		if (cx >= clip_x1) {
			break;
		}
	}
}

static void draw_scrolling_song_title(uint16_t y, const char *title)
{
	if (title == NULL || title[0] == '\0') {
		return;
	}

	uint16_t text_px = ui_text_width_compact2x(title);

	if (text_px <= MEDIA_TITLE_VIEW_PX) {
		ui_draw_text_compact2x((uint16_t)MEDIA_TITLE_CLIP_X0, y,
				       title, LPM_BLACK, LPM_WHITE);
		return;
	}

	int64_t elapsed_ms = k_uptime_get() - md_title_since_ms;

	if (elapsed_ms < 0) {
		elapsed_ms = 0;
	}

	uint32_t span_px = (uint32_t)text_px + (uint32_t)MEDIA_MARQUEE_GAP_PX;
	int64_t scroll_dur_ms = ((int64_t)span_px * 1000LL) / MEDIA_MARQUEE_SPEED_PXS;
	int64_t cycle_ms = MEDIA_MARQUEE_PAUSE_MS + scroll_dur_ms;
	int64_t phase_ms = (cycle_ms > 0) ? (elapsed_ms % cycle_ms) : 0;

	int32_t offset_px = 0;

	if (phase_ms > MEDIA_MARQUEE_PAUSE_MS) {
		offset_px = (int32_t)(((phase_ms - MEDIA_MARQUEE_PAUSE_MS) *
				       MEDIA_MARQUEE_SPEED_PXS) / 1000LL);
		if (offset_px > (int32_t)span_px) {
			offset_px = (int32_t)span_px;
		}
	}

	int16_t x1 = (int16_t)(MEDIA_TITLE_CLIP_X0 - offset_px);
	int16_t x2 = (int16_t)(x1 + (int16_t)span_px);

	draw_text_compact2x_clipped(x1, y, MEDIA_TITLE_CLIP_X0, MEDIA_TITLE_CLIP_X1,
				    title, LPM_BLACK, LPM_WHITE);
	if (x2 < MEDIA_TITLE_CLIP_X1) {
		draw_text_compact2x_clipped(x2, y, MEDIA_TITLE_CLIP_X0, MEDIA_TITLE_CLIP_X1,
					    title, LPM_BLACK, LPM_WHITE);
	}
}

/* Split artist across up to 2 lines of max_px in 1x font on the right of album art */
static void draw_wrapped_artist_2lines(uint16_t x, uint16_t y0, const char *str, uint16_t max_px)
{
	if (str == NULL || str[0] == '\0') {
		return;
	}

	size_t max_chars = max_px / 6U;

	if (max_chars >= 19U) {
		max_chars = 19U;
	}

	char line1[20];
	char line2[20];
	size_t n = strlen(str);
	size_t fit = 0U;
	size_t last_sp = 0U;

	while (fit < n && fit < max_chars) {
		if (str[fit] == ' ') {
			last_sp = fit;
		}
		fit++;
	}

	size_t cut = fit;

	if (fit < n && str[fit] != ' ' && last_sp > 0U) {
		cut = last_sp;
	}
	if (cut == 0U && n > 0U) {
		cut = MIN(n, max_chars);
	}

	memcpy(line1, str, cut);
	line1[cut] = '\0';
	ui_draw_text(x, y0, line1, LPM_BLACK, LPM_WHITE, 1U);

	const char *rem = str + cut;

	while (*rem == ' ') {
		rem++;
	}
	if (*rem != '\0') {
		size_t fit2 = MIN(strlen(rem), max_chars);

		memcpy(line2, rem, fit2);
		line2[fit2] = '\0';
		ui_draw_text(x, (uint16_t)(y0 + 11U), line2, LPM_BLACK, LPM_WHITE, 1U);
	}
}

static void media_on_render(enum watch_power_state pwr_state)
{
	ARG_UNUSED(pwr_state);
	ble_mgr_get_snapshot(&md_ble);

#if defined(CONFIG_BT)
	if (md_ble.state != WATCH_BLE_STATE_CONNECTED) {
		if (md_meta_valid || md_art_valid) {
			media_app_clear();
		}
	}
#endif

	int64_t now_ms = k_uptime_get();

	if (md_meta_valid && md_playing && md_dur_sec > 0U &&
	    (now_ms - md_last_pos_ms) >= 1000LL) {
		uint32_t dt_s = (uint32_t)((now_ms - md_last_pos_ms) / 1000LL);

		md_pos_sec = MIN(md_dur_sec, md_pos_sec + dt_s);
		md_last_pos_ms += (int64_t)dt_s * 1000LL;
	}

	gfx_clear(LPM_WHITE);

	/* 1. Top-Left: 72x72 8-Color Dithered Album Cover inside 74x74 1px border (x=6..79, y=6..79) */
	gfx_draw_rect(6U, 6U, (uint16_t)(MEDIA_ART_W + 2U), (uint16_t)(MEDIA_ART_H + 2U),
		      1U, LPM_BLACK);
	if (md_meta_valid && md_art_valid) {
		for (uint16_t ry = 0U; ry < MEDIA_ART_H; ry++) {
			const uint8_t *row = md_art_packed[ry];
			uint16_t py = (uint16_t)(7U + ry);

			for (uint16_t xb = 0U; xb < MEDIA_ART_ROW_BYTES; xb++) {
				uint8_t b = row[xb];

				lpm_fb_set_pixel((uint16_t)(7U + xb * 2U), py,
						 (uint8_t)(b & 0x07U));
				lpm_fb_set_pixel((uint16_t)(8U + xb * 2U), py,
						 (uint8_t)((b >> 4U) & 0x07U));
			}
		}
	}

	/* 2. Top-Right: Player App Name + Play/Pause Badge + Artist (x=86..170) */
	gfx_draw_hline(86U, 26U, 84U, LPM_BLACK);
	if (md_meta_valid) {
		ui_draw_text(86U, 10U, md_app, LPM_BLACK, LPM_WHITE, 1U);
		draw_play_badge(152U, 6U, md_playing);
		draw_wrapped_artist_2lines(86U, 34U, md_artist, 84U);

		/* 3. Below Album Art (y = 88..101): Full-Width Song Title (scrolls if > 164 px) */
		draw_scrolling_song_title(88U, md_title);
	}

	/* 4. Track Elapsed / Duration Progress Bar (moved down: y = 116..137) */
	char pos_buf[12];
	char dur_buf[12];
	uint32_t pos_clamped = (md_dur_sec > 0U && md_pos_sec > md_dur_sec)
		? md_dur_sec
		: md_pos_sec;

	if (md_meta_valid && md_dur_sec > 0U) {
		snprintf(pos_buf, sizeof(pos_buf), "%02u:%02u",
			 (unsigned int)(pos_clamped / 60U), (unsigned int)(pos_clamped % 60U));
		snprintf(dur_buf, sizeof(dur_buf), "%02u:%02u",
			 (unsigned int)(md_dur_sec / 60U), (unsigned int)(md_dur_sec % 60U));
	} else {
		snprintf(pos_buf, sizeof(pos_buf), "--:--");
		snprintf(dur_buf, sizeof(dur_buf), "--:--");
	}

	ui_draw_text(6U, 116U, pos_buf, LPM_BLACK, LPM_WHITE, 1U);
	uint16_t dw = ui_text_width(dur_buf, 1U);

	ui_draw_text((uint16_t)(169U - dw), 116U, dur_buf, LPM_BLACK, LPM_WHITE, 1U);

	const uint16_t pb_x = 6U;
	const uint16_t pb_y = 127U;
	const uint16_t pb_w = 164U;
	const uint16_t pb_h = 10U;

	gfx_draw_rect(pb_x, pb_y, pb_w, pb_h, 1U, LPM_BLACK);
	if (md_meta_valid && md_dur_sec > 0U) {
		uint16_t fill_w = (uint16_t)(((uint32_t)(pb_w - 2U) * pos_clamped) / md_dur_sec);

		if (fill_w > 0U) {
			gfx_fill_rect((uint16_t)(pb_x + 1U), (uint16_t)(pb_y + 1U),
				      fill_w, (uint16_t)(pb_h - 2U), LPM_CYAN);
		}
	}

	/* 5. Phone Volume Bar (moved down: y = 155..165) */
	ui_draw_text(6U, 156U, "Vol", LPM_BLACK, LPM_WHITE, 1U);
	const uint16_t vb_x = 28U;
	const uint16_t vb_y = 155U;
	const uint16_t vb_w = 112U;
	const uint16_t vb_h = 10U;

	gfx_draw_rect(vb_x, vb_y, vb_w, vb_h, 1U, LPM_BLACK);
	if (md_meta_valid) {
		uint16_t vfill = (uint16_t)(((uint32_t)(vb_w - 2U) * md_vol_pct) / 100U);

		if (vfill > 0U) {
			gfx_fill_rect((uint16_t)(vb_x + 1U), (uint16_t)(vb_y + 1U),
				      vfill, (uint16_t)(vb_h - 2U), LPM_GREEN);
		}
	}

	char vbuf[8];

	if (md_meta_valid) {
		snprintf(vbuf, sizeof(vbuf), "%u%%", (unsigned int)md_vol_pct);
	} else {
		snprintf(vbuf, sizeof(vbuf), "--%%");
	}
	uint16_t vw = ui_text_width(vbuf, 1U);

	ui_draw_text((uint16_t)(169U - vw), 156U, vbuf, LPM_BLACK, LPM_WHITE, 1U);
}

WATCH_APP_DEFINE(app_01c_media,
	.name = "Media",
	.active_tick_ms = 500U, /* 2 Hz refresh while open to advance track progress smoothly */
	.inactivity_timeout_ms = 60000U,
	.sensor_leases = WATCH_LEASE_NONE,
	.on_enter = media_on_enter,
	.on_exit = NULL,
	.on_event = media_on_event,
	.on_input = media_on_input,
	.on_render = media_on_render,
);
