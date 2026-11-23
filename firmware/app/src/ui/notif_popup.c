/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Ephemeral Full-Screen Notification Popup View (y = 24..175 below Status Bar)
 *
 * Supports:
 *   - Inline 8-color pixel-art glyphs encoded as single control bytes (0x0B, 0x0E..0x1F)
 *     for Wordle/Connections colored squares, circles, hearts, smileys, thumbs-up, flame, etc.
 *   - Explicit '\n' line breaks for multi-line messages and Wordle grids.
 *   - Smooth 24 FPS horizontal marquee scrolling for long titles/sources (> 160 px).
 */

#include "ui/notif_popup.h"
#include "ui/status_bar.h"
#include "ui/gfx.h"
#include "ui/fonts.h"
#include "hal/lpm013m126a.h"
#include "managers/ble_mgr.h"
#include "managers/feedback_mgr.h"
#include "managers/power_mgr.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <zephyr/kernel.h>

#define NOTIF_MAX_LINES        28U
#define NOTIF_LINE_BUF_CAP     32U
#define NOTIF_MAX_LINE_PX     158U /* x = 10..168 (left scrollbar at x = 2..5) */
#define NOTIF_HEADER_VIEW_PX  160U /* x = 8..168 */
#define NOTIF_VISIBLE_LINES     6U

/* Marquee tuning: 1000 ms initial dwell, 48 px/sec (2 px @ 24 FPS), 44 px loop gap */
#define MARQUEE_PAUSE_MS     1000LL
#define MARQUEE_SPEED_PX_S     48LL
#define MARQUEE_GAP_PX         44U

/* Compact 1-byte inline color icon escape codes (valid 1-byte UTF-8 control codes) */
#define ICON_STAR         0x0BU /* Yellow Star        */
#define ICON_CHECK        0x0EU /* Green Checkmark    */
#define ICON_CROSS        0x0FU /* Red Cross          */
#define ICON_SQ_GREEN     0x10U /* Green Square       */
#define ICON_SQ_YELLOW    0x11U /* Yellow Square      */
#define ICON_SQ_WHITE     0x12U /* White Square       */
#define ICON_SQ_BLACK     0x13U /* Black Square       */
#define ICON_SQ_RED       0x14U /* Red Square         */
#define ICON_SQ_BLUE      0x15U /* Blue Square        */
#define ICON_SQ_PURPLE    0x16U /* Purple/Magenta Sq  */
#define ICON_SQ_ORANGE    0x17U /* Orange (R+Y) Sq    */
#define ICON_CIR_GREEN    0x18U /* Green Circle       */
#define ICON_CIR_YELLOW   0x19U /* Yellow Circle      */
#define ICON_CIR_RED      0x1AU /* Red Circle         */
#define ICON_CIR_BLUE     0x1BU /* Blue Circle        */
#define ICON_HEART        0x1CU /* Red Heart          */
#define ICON_SMILE        0x1DU /* Yellow Smiley      */
#define ICON_THUMBS_UP    0x1EU /* Thumbs Up          */
#define ICON_FLAME        0x1FU /* Red/Yellow Flame   */

#define ICON_GLYPH_ADV_PX 13U

static bool notif_active;
static bool notif_urgent;
static int64_t notif_expire_ms;
static int64_t notif_shown_ms;
static char notif_source[48];
static char notif_title[64];
static uint16_t notif_source_px;
static uint16_t notif_title_px;
static char notif_lines[NOTIF_MAX_LINES][NOTIF_LINE_BUF_CAP];
static uint8_t notif_line_count;
static uint8_t notif_scroll_top;

static inline bool is_inline_icon(unsigned char c)
{
	return (c == ICON_STAR || c == ICON_CHECK || c == ICON_CROSS ||
		(c >= ICON_SQ_GREEN && c <= ICON_FLAME));
}

static uint16_t glyph_advance_px(char ch)
{
	unsigned char c = (unsigned char)ch;

	if (is_inline_icon(c)) {
		return ICON_GLYPH_ADV_PX;
	}
	return (ch == ':' || ch == '.' || ch == ' ') ? 6U : 11U;
}

static uint16_t measure_rich_text_px(const char *str)
{
	if (str == NULL || str[0] == '\0') {
		return 0U;
	}
	uint16_t w = 0U;

	while (*str != '\0') {
		w = (uint16_t)(w + glyph_advance_px(*str++));
	}
	return (w > 0U) ? (uint16_t)(w - 1U) : 0U;
}

static inline void set_px_clip(int16_t x, uint16_t y,
			       int16_t clip_x0, int16_t clip_x1, uint8_t color)
{
	if (x >= clip_x0 && x < clip_x1 && y < LPM_HEIGHT) {
		lpm_fb_set_pixel((uint16_t)x, y, color);
	}
}

static void draw_color_square(int16_t x, uint16_t y, int16_t clip_x0, int16_t clip_x1,
			      uint8_t fill_col, bool dither_orange, bool border_black)
{
	/* 12x12 tile vertically centered in the 14px line height (y+1 .. y+12) */
	const uint16_t y0 = (uint16_t)(y + 1U);

	for (uint16_t r = 0U; r < 12U; r++) {
		for (uint16_t c = 0U; c < 12U; c++) {
			bool edge = (r == 0U || r == 11U || c == 0U || c == 11U);
			uint8_t col;

			if (edge && border_black) {
				col = LPM_BLACK;
			} else if (dither_orange) {
				col = (((r + c) & 1U) == 0U) ? LPM_RED : LPM_YELLOW;
			} else {
				col = fill_col;
			}
			set_px_clip((int16_t)(x + (int16_t)c), (uint16_t)(y0 + r),
				    clip_x0, clip_x1, col);
		}
	}
}

static void draw_color_circle(int16_t x, uint16_t y, int16_t clip_x0, int16_t clip_x1,
			      uint8_t fill_col)
{
	const uint16_t y0 = (uint16_t)(y + 1U);

	for (int16_t r = 0; r < 12; r++) {
		int16_t dy = r * 2 - 11;

		for (int16_t c = 0; c < 12; c++) {
			int16_t dx = c * 2 - 11;
			int16_t d2 = dx * dx + dy * dy;

			if (d2 <= 125) {
				uint8_t col = (d2 > 85) ? LPM_BLACK : fill_col;

				set_px_clip((int16_t)(x + c), (uint16_t)(y0 + (uint16_t)r),
					    clip_x0, clip_x1, col);
			}
		}
	}
}

static void draw_bitmap_12x12(int16_t x, uint16_t y, int16_t clip_x0, int16_t clip_x1,
			      const char *const rows[12])
{
	const uint16_t y0 = (uint16_t)(y + 1U);

	for (uint16_t r = 0U; r < 12U; r++) {
		for (uint16_t c = 0U; c < 12U; c++) {
			char ch = rows[r][c];
			uint8_t col;

			switch (ch) {
			case 'K':
				col = LPM_BLACK;
				break;
			case 'R':
				col = LPM_RED;
				break;
			case 'G':
				col = LPM_GREEN;
				break;
			case 'Y':
				col = LPM_YELLOW;
				break;
			case 'B':
				col = LPM_BLUE;
				break;
			case 'W':
				col = LPM_WHITE;
				break;
			default:
				continue;
			}
			set_px_clip((int16_t)(x + (int16_t)c), (uint16_t)(y0 + r),
				    clip_x0, clip_x1, col);
		}
	}
}

static uint16_t draw_inline_icon_clipped(int16_t x, uint16_t y,
					 int16_t clip_x0, int16_t clip_x1,
					 unsigned char code)
{
	if (x + (int16_t)ICON_GLYPH_ADV_PX <= clip_x0 || x >= clip_x1) {
		return ICON_GLYPH_ADV_PX;
	}

	switch (code) {
	case ICON_SQ_GREEN:
		draw_color_square(x, y, clip_x0, clip_x1, LPM_GREEN, false, true);
		break;
	case ICON_SQ_YELLOW:
		draw_color_square(x, y, clip_x0, clip_x1, LPM_YELLOW, false, true);
		break;
	case ICON_SQ_WHITE:
		draw_color_square(x, y, clip_x0, clip_x1, LPM_WHITE, false, true);
		break;
	case ICON_SQ_BLACK:
		draw_color_square(x, y, clip_x0, clip_x1, LPM_BLACK, false, true);
		break;
	case ICON_SQ_RED:
		draw_color_square(x, y, clip_x0, clip_x1, LPM_RED, false, true);
		break;
	case ICON_SQ_BLUE:
		draw_color_square(x, y, clip_x0, clip_x1, LPM_BLUE, false, true);
		break;
	case ICON_SQ_PURPLE:
		draw_color_square(x, y, clip_x0, clip_x1, LPM_MAGENTA, false, true);
		break;
	case ICON_SQ_ORANGE:
		draw_color_square(x, y, clip_x0, clip_x1, LPM_YELLOW, true, true);
		break;
	case ICON_CIR_GREEN:
		draw_color_circle(x, y, clip_x0, clip_x1, LPM_GREEN);
		break;
	case ICON_CIR_YELLOW:
		draw_color_circle(x, y, clip_x0, clip_x1, LPM_YELLOW);
		break;
	case ICON_CIR_RED:
		draw_color_circle(x, y, clip_x0, clip_x1, LPM_RED);
		break;
	case ICON_CIR_BLUE:
		draw_color_circle(x, y, clip_x0, clip_x1, LPM_BLUE);
		break;
	case ICON_HEART: {
		static const char *const heart[12] = {
			"............",
			"..KKK..KKK..",
			".KRRRK.KRRK.",
			"KRRRRRKRRRRK",
			"KRRRRRRRRRRK",
			"KRRRRRRRRRRK",
			".KRRRRRRRRK.",
			"..KRRRRRRK..",
			"...KRRRRK...",
			"....KRRK....",
			".....KK.....",
			"............",
		};
		draw_bitmap_12x12(x, y, clip_x0, clip_x1, heart);
		break;
	}
	case ICON_SMILE: {
		static const char *const smile[12] = {
			"...KKKKKK...",
			"..KYYYYYYK..",
			".KYYYYYYYYK.",
			"KYYKKYYKKYYK",
			"KYYKKYYKKYYK",
			"KYYYYYYYYYYK",
			"KYYYYYYYYYYK",
			"KYYKYYYYKYYK",
			".KYYKKKKYYK.",
			"..KYYYYYYK..",
			"...KKKKKK...",
			"............",
		};
		draw_bitmap_12x12(x, y, clip_x0, clip_x1, smile);
		break;
	}
	case ICON_THUMBS_UP: {
		static const char *const thumb[12] = {
			"......KK....",
			".....KYYK...",
			".....KYYK...",
			"....KYYYYK..",
			".KKKYYYYYYK.",
			"KBBKYYYYYYYK",
			"KBBKYYYYYYYK",
			"KBBKYYYYYYYK",
			"KBBKYYYYYYK.",
			"KBBKYYYYYK..",
			".KKKKKKKK...",
			"............",
		};
		draw_bitmap_12x12(x, y, clip_x0, clip_x1, thumb);
		break;
	}
	case ICON_FLAME: {
		static const char *const flame[12] = {
			".....KK.....",
			"....KRRK....",
			"....KRRRK...",
			"...KRRRRK...",
			"..KRRYRRRK..",
			".KRRYRYRRRK.",
			".KRRYYYRRRK.",
			".KRRYYYRRRK.",
			"..KRRYYRRK..",
			"...KRRRRK...",
			"....KKKK....",
			"............",
		};
		draw_bitmap_12x12(x, y, clip_x0, clip_x1, flame);
		break;
	}
	case ICON_STAR: {
		static const char *const star[12] = {
			".....KK.....",
			"....KYYK....",
			"....KYYK....",
			"KKKKYYYYKKKK",
			".KYYYYYYYYK.",
			"..KYYYYYYK..",
			"...KYYYYK...",
			"..KYYYYYYK..",
			"..KYYKKYYK..",
			".KYYK..KYYK.",
			".KKK....KKK.",
			"............",
		};
		draw_bitmap_12x12(x, y, clip_x0, clip_x1, star);
		break;
	}
	case ICON_CHECK: {
		static const char *const chk[12] = {
			"KKKKKKKKKKKK",
			"KGGGGGGGGGGK",
			"KGGGGGGGGWGK",
			"KGGGGGGGWWGK",
			"KGGGGGGWWGGK",
			"KGWGGGWWGGGK",
			"KGWWGWWGGGGK",
			"KGGWWWGGGGGK",
			"KGGGWWGGGGGK",
			"KGGGGGGGGGGK",
			"KKKKKKKKKKKK",
			"............",
		};
		draw_bitmap_12x12(x, y, clip_x0, clip_x1, chk);
		break;
	}
	case ICON_CROSS: {
		static const char *const crs[12] = {
			"............",
			".KK......KK.",
			"KRRK....KRRK",
			".KRRK..KRRK.",
			"..KRRKKRRK..",
			"...KRRRRK...",
			"...KRRRRK...",
			"..KRRKKRRK..",
			".KRRK..KRRK.",
			"KRRK....KRRK",
			".KK......KK.",
			"............",
		};
		draw_bitmap_12x12(x, y, clip_x0, clip_x1, crs);
		break;
	}
	default:
		break;
	}
	return ICON_GLYPH_ADV_PX;
}

static void draw_rich_text_clipped(int16_t x, uint16_t y,
				   int16_t clip_x0, int16_t clip_x1,
				   const char *str, uint8_t fg, uint8_t bg)
{
	int16_t cx = x;

	while (*str != '\0') {
		unsigned char uc = (unsigned char)*str++;

		if (is_inline_icon(uc)) {
			cx = (int16_t)(cx + (int16_t)draw_inline_icon_clipped(
				cx, y, clip_x0, clip_x1, uc));
		} else {
			cx = (int16_t)(cx + (int16_t)lpm_fb_draw_char_compact2x_clipped(
				cx, y, clip_x0, clip_x1, (char)uc, fg, bg));
		}
		if (cx >= clip_x1) {
			break;
		}
	}
}

static void draw_marquee_line(uint16_t y, const char *str, uint16_t text_px,
			      uint8_t fg, uint8_t bg)
{
	const int16_t clip_x0 = 8;
	const int16_t clip_x1 = 168;

	if (text_px <= NOTIF_HEADER_VIEW_PX) {
		draw_rich_text_clipped(clip_x0, y, clip_x0, clip_x1, str, fg, bg);
		return;
	}

	int64_t elapsed_ms = k_uptime_get() - notif_shown_ms;

	if (elapsed_ms < 0) {
		elapsed_ms = 0;
	}

	uint32_t span_px = (uint32_t)text_px + (uint32_t)MARQUEE_GAP_PX;
	int64_t scroll_dur_ms = ((int64_t)span_px * 1000LL) / MARQUEE_SPEED_PX_S;
	int64_t cycle_ms = MARQUEE_PAUSE_MS + scroll_dur_ms;
	int64_t phase_ms = (cycle_ms > 0) ? (elapsed_ms % cycle_ms) : 0;

	int32_t offset_px = 0;

	if (phase_ms > MARQUEE_PAUSE_MS) {
		offset_px = (int32_t)(((phase_ms - MARQUEE_PAUSE_MS) * MARQUEE_SPEED_PX_S) / 1000LL);
		if (offset_px > (int32_t)span_px) {
			offset_px = (int32_t)span_px;
		}
	}

	int16_t x1 = (int16_t)(clip_x0 - offset_px);
	int16_t x2 = (int16_t)(x1 + (int16_t)span_px);

	draw_rich_text_clipped(x1, y, clip_x0, clip_x1, str, fg, bg);
	if (x2 < clip_x1) {
		draw_rich_text_clipped(x2, y, clip_x0, clip_x1, str, fg, bg);
	}
}

static void copy_clean_text(char *dst, size_t dst_cap, const char *src,
			    size_t src_len, bool keep_newlines)
{
	size_t j = 0U;

	for (size_t i = 0U; i < src_len && src[i] != '\0' && j + 1U < dst_cap; i++) {
		unsigned char c = (unsigned char)src[i];

		if (c == '\r') {
			continue;
		}
		if (c == '\n') {
			dst[j++] = keep_newlines ? '\n' : ' ';
			continue;
		}
		if (c == '\t') {
			dst[j++] = ' ';
			continue;
		}
		if ((c >= 32U && c <= 126U) || is_inline_icon(c)) {
			dst[j++] = (char)c;
		}
	}
	dst[j] = '\0';
}

static void wrap_body_text(const char *body)
{
	notif_line_count = 0U;
	notif_scroll_top = 0U;

	if (body == NULL || body[0] == '\0') {
		snprintf(notif_lines[0], sizeof(notif_lines[0]), "(NO TEXT)");
		notif_line_count = 1U;
		return;
	}

	char clean[256];

	copy_clean_text(clean, sizeof(clean), body, strlen(body), true);

	const char *p = clean;

	while (*p != '\0' && notif_line_count < NOTIF_MAX_LINES) {
		/* Collapse consecutive blank lines (e.g. Wordle double newline) into a crisp break */
		while (*p == ' ') {
			p++;
		}
		if (*p == '\n') {
			p++;
			continue;
		}
		if (*p == '\0') {
			break;
		}

		/* Measure how many characters fit within NOTIF_MAX_LINE_PX (158 px) before '\n' */
		uint16_t w = 0U;
		size_t fit = 0U;
		size_t last_space = 0U;
		bool hit_newline = false;

		while (p[fit] != '\0' && (fit + 1U) < NOTIF_LINE_BUF_CAP) {
			if (p[fit] == '\n') {
				hit_newline = true;
				break;
			}
			uint16_t adv = glyph_advance_px(p[fit]);

			if ((uint16_t)(w + adv - 1U) > NOTIF_MAX_LINE_PX) {
				break;
			}
			if (p[fit] == ' ') {
				last_space = fit;
			}
			w = (uint16_t)(w + adv);
			fit++;
		}

		size_t cut = fit;

		if (!hit_newline && p[fit] != '\0' && p[fit] != ' ' && last_space > 0U) {
			cut = last_space;
		}
		if (cut == 0U) {
			cut = 1U;
		}

		memcpy(notif_lines[notif_line_count], p, cut);
		notif_lines[notif_line_count][cut] = '\0';
		notif_line_count++;
		p += cut;
		if (hit_newline && *p == '\n') {
			p++;
		}
	}

	if (notif_line_count == 0U) {
		snprintf(notif_lines[0], sizeof(notif_lines[0]), "(EMPTY)");
		notif_line_count = 1U;
	}
}

void notif_popup_show_ex(bool urgent, bool silent, const char *source,
			 const char *title, const char *body)
{
	const char *src_str = (source != NULL && source[0] != '\0')
		? source
		: (urgent ? "Phone Call" : "Notification");
	const char *ttl_str = (title != NULL && title[0] != '\0')
		? title
		: "Alert";

	copy_clean_text(notif_source, sizeof(notif_source), src_str, strlen(src_str), false);
	copy_clean_text(notif_title, sizeof(notif_title), ttl_str, strlen(ttl_str), false);
	notif_source_px = measure_rich_text_px(notif_source);
	notif_title_px = measure_rich_text_px(notif_title);
	wrap_body_text(body);

	notif_urgent = urgent;
	notif_active = true;
	notif_shown_ms = k_uptime_get();
	notif_expire_ms = urgent ? 0 : (notif_shown_ms + (int64_t)NOTIF_AUTODISMISS_MS);

	/* Only beep/buzz when not silenced (never turn on LED backlight for notifications) */
	if (!silent) {
		if (urgent) {
			feedback_mgr_start_urgent_notif();
		} else {
			feedback_mgr_chirp();
		}
	}
}

void notif_popup_show(bool urgent, const char *source,
		      const char *title, const char *body)
{
	notif_popup_show_ex(urgent, false, source, title, body);
}

void notif_popup_show_wire(const char *payload)
{
	if (payload == NULL || payload[0] == '\0') {
		return;
	}

	uint8_t flags = (payload[0] >= '0' && payload[0] <= '3')
		? (uint8_t)(payload[0] - '0')
		: 0U;
	bool urgent = (flags & 0x01U) != 0U;
	bool silent = ((flags & 0x02U) != 0U) || feedback_mgr_is_quiet_hours_active();
	const char *p = payload;

	if (p[0] != '\0' && p[1] == ':') {
		p += 2;
	}

	char src[48] = "Notification";
	char ttl[64] = "Message";
	const char *bdy = "";

	const char *sep1 = strchr(p, '|');

	if (sep1 == NULL) {
		bdy = p;
	} else {
		size_t src_len = (size_t)(sep1 - p);

		copy_clean_text(src, sizeof(src), p, src_len, false);
		const char *p2 = sep1 + 1;
		const char *sep2 = strchr(p2, '|');

		if (sep2 == NULL) {
			bdy = p2;
		} else {
			size_t ttl_len = (size_t)(sep2 - p2);

			copy_clean_text(ttl, sizeof(ttl), p2, ttl_len, false);
			bdy = sep2 + 1;
		}
	}

	notif_popup_show_ex(urgent, silent, src, ttl, bdy);
}

void notif_popup_show_pairing_pin(uint32_t passkey)
{
	char pin_title[24];

	snprintf(pin_title, sizeof(pin_title), "PIN: %06u", (unsigned int)(passkey % 1000000U));
	notif_popup_show(false, "Bluetooth Pairing", pin_title,
			 "Enter this 6-digit PIN on your phone to pair and encrypt.");
	notif_expire_ms = k_uptime_get() + 45000LL;
}

void notif_popup_dismiss(void)
{
	if (!notif_active) {
		return;
	}
	notif_active = false;
	notif_urgent = false;
	notif_expire_ms = 0;
	if (feedback_mgr_is_finding_watch()) {
		feedback_mgr_stop_melody();
	}
}

bool notif_popup_is_active(void)
{
	if (!notif_active) {
		return false;
	}
	if (notif_expire_ms > 0 && k_uptime_get() >= notif_expire_ms) {
		notif_active = false;
		notif_expire_ms = 0;
		return false;
	}
	return true;
}

bool notif_popup_needs_anim(void)
{
	if (!notif_popup_is_active()) {
		return false;
	}
	return (notif_title_px > NOTIF_HEADER_VIEW_PX) ||
	       (notif_source_px > NOTIF_HEADER_VIEW_PX);
}

uint32_t notif_popup_remaining_ms(void)
{
	if (!notif_popup_is_active() || notif_expire_ms <= 0) {
		return 0U;
	}
	int64_t rem = notif_expire_ms - k_uptime_get();

	return (rem > 0) ? (uint32_t)rem : 1U;
}

bool notif_popup_on_input(const struct watch_input_msg *in)
{
	if (in == NULL || !notif_popup_is_active()) {
		return false;
	}

	/* Allow SW_2 (Top-Left) long press to pass through for 5s backlight + LED2 time circle */
	if (in->button == WATCH_BTN_SW2_TOP_LEFT &&
	    in->type == WATCH_INPUT_LONG_PRESS) {
		return false;
	}

	/* Bottom-Right (SW_4) short press dismisses the notification */
	if (in->button == WATCH_BTN_SW4_BOTTOM_RIGHT &&
	    in->type == WATCH_INPUT_SHORT_PRESS) {
		feedback_mgr_click();
		notif_popup_dismiss();
		return true;
	}

	if (in->type != WATCH_INPUT_SHORT_PRESS &&
	    in->type != WATCH_INPUT_REPEAT) {
		return true;
	}

	/* Scrolling silences any active urgent call buzzer so user can read in peace */
	if (feedback_mgr_is_finding_watch()) {
		feedback_mgr_stop_melody();
	}

	uint8_t max_top = (notif_line_count > NOTIF_VISIBLE_LINES)
		? (uint8_t)(notif_line_count - NOTIF_VISIBLE_LINES)
		: 0U;

	if (in->button == WATCH_BTN_SW2_TOP_LEFT) {
		/* Scroll Up */
		feedback_mgr_click();
		if (notif_scroll_top > 0U) {
			notif_scroll_top--;
		}
		if (!notif_urgent) {
			notif_expire_ms = k_uptime_get() + (int64_t)NOTIF_AUTODISMISS_MS;
		}
		return true;
	}

	if (in->button == WATCH_BTN_SW3_BOTTOM_LEFT ||
	    in->button == WATCH_BTN_SW1_TOP_RIGHT) {
		/* Scroll Down */
		feedback_mgr_click();
		if (notif_scroll_top < max_top) {
			notif_scroll_top++;
		}
		if (!notif_urgent) {
			notif_expire_ms = k_uptime_get() + (int64_t)NOTIF_AUTODISMISS_MS;
		}
		return true;
	}

	return true;
}

void notif_popup_render(void)
{
	struct watch_ble_msg ble_snap;
	struct watch_power_msg pwr_snap;

	ble_mgr_get_snapshot(&ble_snap);
	power_mgr_get_snapshot(&pwr_snap);

	gfx_clear(LPM_WHITE);

	/* 1. Top Status Bar (y = 0..23) — shows Muted Speaker or Quiet Moon icon */
	ui_draw_status_bar(&ble_snap, &pwr_snap);

	/* 2. Full-width Notification Header Band (y = 24..43) */
	uint8_t hdr_bg = notif_urgent ? LPM_RED : LPM_BLACK;

	gfx_fill_rect(0U, 24U, LPM_WIDTH, 20U, hdr_bg);
	draw_marquee_line(27U, notif_source, notif_source_px, LPM_WHITE, hdr_bg);

	/* 3. Sender / Title Band (y = 44..63, 2px divider at y = 64..65, 24 FPS marquee if long) */
	draw_marquee_line(47U, notif_title, notif_title_px, LPM_BLACK, LPM_WHITE);
	gfx_fill_rect(0U, 64U, LPM_WIDTH, 2U, LPM_BLACK);

	/* 4. Left-Edge Vertical Scrollbar (x = 2..5, y = 69..168, matches Settings/Sensors) */
	if (notif_line_count > NOTIF_VISIBLE_LINES) {
		const uint16_t sb_x = 2U;
		const uint16_t sb_y = 69U;
		const uint16_t sb_w = 4U;
		const uint16_t sb_h = 99U;

		gfx_draw_rect(sb_x, sb_y, sb_w, sb_h, 1U, LPM_BLACK);

		uint16_t thumb_h = (uint16_t)((sb_h * NOTIF_VISIBLE_LINES) / notif_line_count);

		if (thumb_h < 12U) {
			thumb_h = 12U;
		}
		uint8_t max_top = (uint8_t)(notif_line_count - NOTIF_VISIBLE_LINES);
		uint16_t travel = (uint16_t)(sb_h - thumb_h);
		uint16_t thumb_y = (uint16_t)(sb_y + ((uint32_t)travel * notif_scroll_top) / max_top);

		gfx_fill_rect(sb_x, thumb_y, sb_w, thumb_h, LPM_BLACK);
	}

	/* 5. Word-Wrapped Scrollable Body (6 visible lines at x = 10..168, y = 69..168) */
	for (uint8_t slot = 0U; slot < NOTIF_VISIBLE_LINES; slot++) {
		uint8_t idx = (uint8_t)(notif_scroll_top + slot);

		if (idx >= notif_line_count) {
			break;
		}
		uint16_t ly = (uint16_t)(69U + (uint16_t)slot * 17U);

		draw_rich_text_clipped(10, ly, 10, 168, notif_lines[idx], LPM_BLACK, LPM_WHITE);
	}
}
