/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Ephemeral Full-Screen Notification Popup View (y = 24..175 below Status Bar)
 */

#include "ui/notif_popup.h"
#include "ui/status_bar.h"
#include "ui/gfx.h"
#include "ui/fonts.h"
#include "managers/ble_mgr.h"
#include "managers/feedback_mgr.h"
#include "managers/power_mgr.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <zephyr/kernel.h>

#define NOTIF_MAX_LINES       24U
#define NOTIF_LINE_CHARS      16U
#define NOTIF_VISIBLE_LINES    5U

static bool notif_active;
static bool notif_urgent;
static int64_t notif_expire_ms;
static char notif_source[18];
static char notif_title[24];
static char notif_lines[NOTIF_MAX_LINES][NOTIF_LINE_CHARS + 1U];
static uint8_t notif_line_count;
static uint8_t notif_scroll_top;

static void copy_upper_clean(char *dst, size_t dst_cap, const char *src, size_t src_len)
{
	size_t j = 0U;

	for (size_t i = 0U; i < src_len && src[i] != '\0' && j + 1U < dst_cap; i++) {
		unsigned char c = (unsigned char)src[i];

		if (c == '\r' || c == '\n' || c == '\t') {
			c = ' ';
		}
		if (c >= 'a' && c <= 'z') {
			c = (unsigned char)(c - 'a' + 'A');
		}
		if (c >= 32U && c <= 126U) {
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

	copy_upper_clean(clean, sizeof(clean), body, strlen(body));

	const char *p = clean;

	while (*p != '\0' && notif_line_count < NOTIF_MAX_LINES) {
		while (*p == ' ') {
			p++;
		}
		if (*p == '\0') {
			break;
		}

		size_t rem = strlen(p);

		if (rem <= NOTIF_LINE_CHARS) {
			memcpy(notif_lines[notif_line_count], p, rem);
			notif_lines[notif_line_count][rem] = '\0';
			notif_line_count++;
			break;
		}

		/* Find last space within NOTIF_LINE_CHARS for clean word wrap */
		size_t cut = NOTIF_LINE_CHARS;

		while (cut > 0U && p[cut] != ' ') {
			cut--;
		}
		if (cut == 0U) {
			/* Single long token > 21 chars: hard-break at line width */
			cut = NOTIF_LINE_CHARS;
		}

		memcpy(notif_lines[notif_line_count], p, cut);
		notif_lines[notif_line_count][cut] = '\0';
		notif_line_count++;
		p += cut;
	}

	if (notif_line_count == 0U) {
		snprintf(notif_lines[0], sizeof(notif_lines[0]), "(EMPTY)");
		notif_line_count = 1U;
	}
}

void notif_popup_show(bool urgent, const char *source,
		      const char *title, const char *body)
{
	const char *src_str = (source != NULL && source[0] != '\0')
		? source
		: (urgent ? "PHONE CALL" : "NOTIFICATION");
	const char *ttl_str = (title != NULL && title[0] != '\0')
		? title
		: "ALERT";

	copy_upper_clean(notif_source, sizeof(notif_source), src_str, strlen(src_str));
	copy_upper_clean(notif_title, sizeof(notif_title), ttl_str, strlen(ttl_str));
	wrap_body_text(body);

	notif_urgent = urgent;
	notif_active = true;
	notif_expire_ms = urgent ? 0 : (k_uptime_get() + (int64_t)NOTIF_AUTODISMISS_MS);

	if (urgent) {
		feedback_mgr_start_urgent_notif();
	} else {
		feedback_mgr_chirp();
		feedback_mgr_trigger_backlight_5s();
	}
}

void notif_popup_show_wire(const char *payload)
{
	if (payload == NULL || payload[0] == '\0') {
		return;
	}

	bool urgent = (payload[0] == '1');
	const char *p = payload;

	if (p[0] != '\0' && p[1] == ':') {
		p += 2;
	}

	char src[18] = "NOTIFICATION";
	char ttl[24] = "MESSAGE";
	const char *bdy = "";

	const char *sep1 = strchr(p, '|');

	if (sep1 == NULL) {
		bdy = p;
	} else {
		size_t src_len = (size_t)(sep1 - p);

		copy_upper_clean(src, sizeof(src), p, src_len);
		const char *p2 = sep1 + 1;
		const char *sep2 = strchr(p2, '|');

		if (sep2 == NULL) {
			bdy = p2;
		} else {
			size_t ttl_len = (size_t)(sep2 - p2);

			copy_upper_clean(ttl, sizeof(ttl), p2, ttl_len);
			bdy = sep2 + 1;
		}
	}

	notif_popup_show(urgent, src, ttl, bdy);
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
		feedback_mgr_stop_find_my_watch();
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

	/* 1. Top Status Bar (y = 0..23) — shows Muted Speaker icon when sound is OFF */
	ui_draw_status_bar(&ble_snap, &pwr_snap);

	/* 2. Full-width Notification Header Band (y = 24..43) */
	uint8_t hdr_bg = notif_urgent ? LPM_RED : LPM_BLACK;

	gfx_fill_rect(0U, 24U, LPM_WIDTH, 20U, hdr_bg);
	ui_draw_text_compact2x(8U, 29U, notif_source, LPM_WHITE, hdr_bg);

	const char *badge = notif_urgent ? "URGENT" : "NEW";
	uint8_t badge_bg = notif_urgent ? LPM_YELLOW : LPM_WHITE;
	uint16_t bw = (uint16_t)(ui_text_width(badge, 1U) + 8U);
	uint16_t bx = (uint16_t)(168U - bw);

	gfx_fill_chamfer_box(bx, 27U, bw, 14U, badge_bg, LPM_BLACK);
	ui_draw_text((uint16_t)(bx + 4U), 31U, badge, LPM_BLACK, badge_bg, 1U);

	/* 3. Sender / Title Band (y = 44..64) */
	ui_draw_text_compact2x(8U, 49U, notif_title, LPM_BLACK, LPM_WHITE);
	gfx_fill_rect(0U, 64U, LPM_WIDTH, 2U, LPM_BLACK);

	/* 4. Word-Wrapped Scrollable Body (5 visible lines at y = 69..151) */
	for (uint8_t slot = 0U; slot < NOTIF_VISIBLE_LINES; slot++) {
		uint8_t idx = (uint8_t)(notif_scroll_top + slot);

		if (idx >= notif_line_count) {
			break;
		}
		uint16_t ly = (uint16_t)(69U + (uint16_t)slot * 17U);

		ui_draw_text_compact2x(8U, ly, notif_lines[idx], LPM_BLACK, LPM_WHITE);
	}

	/* Vertical Scrollbar on right edge when message exceeds 5 lines */
	if (notif_line_count > NOTIF_VISIBLE_LINES) {
		const uint16_t sb_x = 165U;
		const uint16_t sb_y = 69U;
		const uint16_t sb_w = 5U;
		const uint16_t sb_h = 81U;

		gfx_draw_rect(sb_x, sb_y, sb_w, sb_h, 1U, LPM_BLACK);

		uint16_t thumb_h = (uint16_t)((sb_h * NOTIF_VISIBLE_LINES) / notif_line_count);

		if (thumb_h < 10U) {
			thumb_h = 10U;
		}
		uint8_t max_top = (uint8_t)(notif_line_count - NOTIF_VISIBLE_LINES);
		uint16_t travel = (uint16_t)(sb_h - thumb_h);
		uint16_t thumb_y = (uint16_t)(sb_y + ((uint32_t)travel * notif_scroll_top) / max_top);

		gfx_fill_rect((uint16_t)(sb_x + 1U), thumb_y,
			      (uint16_t)(sb_w - 2U), thumb_h, LPM_BLACK);
	}

	/* 5. Bottom Control & Hint Bar (y = 154..175) */
	gfx_fill_rect(0U, 154U, LPM_WIDTH, 1U, LPM_BLACK);

	char left_hint[24];

	if (notif_line_count > NOTIF_VISIBLE_LINES) {
		uint8_t end_line = (uint8_t)(notif_scroll_top + NOTIF_VISIBLE_LINES);

		if (end_line > notif_line_count) {
			end_line = notif_line_count;
		}
		snprintf(left_hint, sizeof(left_hint), "L/TR:SCR %u-%u/%u",
			 (unsigned int)(notif_scroll_top + 1U),
			 (unsigned int)end_line,
			 (unsigned int)notif_line_count);
	} else if (notif_urgent) {
		snprintf(left_hint, sizeof(left_hint), "CALL / URGENT");
	} else {
		snprintf(left_hint, sizeof(left_hint), "1/1 MESSAGE");
	}
	ui_draw_text(8U, 161U, left_hint, LPM_BLACK, LPM_WHITE, 1U);

	uint8_t dism_bg = notif_urgent ? LPM_RED : LPM_YELLOW;
	uint8_t dism_fg = notif_urgent ? LPM_WHITE : LPM_BLACK;

	gfx_fill_chamfer_box(114U, 157U, 54U, 15U, dism_bg, LPM_BLACK);
	ui_draw_text(120U, 161U, "DISMISS", dism_fg, dism_bg, 1U);
}
