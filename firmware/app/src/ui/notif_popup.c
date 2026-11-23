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

#define NOTIF_MAX_LINES       28U
#define NOTIF_LINE_BUF_CAP    24U
#define NOTIF_MAX_LINE_PX    158U /* x = 10..168 (left scrollbar at x = 2..5) */
#define NOTIF_VISIBLE_LINES    6U

static bool notif_active;
static bool notif_urgent;
static int64_t notif_expire_ms;
static char notif_source[24];
static char notif_title[24];
static char notif_lines[NOTIF_MAX_LINES][NOTIF_LINE_BUF_CAP];
static uint8_t notif_line_count;
static uint8_t notif_scroll_top;

static uint16_t char_advance_compact2x(char ch)
{
	return (ch == ':' || ch == '.' || ch == ' ') ? 6U : 11U;
}

static void copy_upper_clean(char *dst, size_t dst_cap, const char *src, size_t src_len)
{
	size_t j = 0U;

	for (size_t i = 0U; i < src_len && src[i] != '\0' && j + 1U < dst_cap; i++) {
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

static void clamp_compact2x_px(char *str, uint16_t max_px)
{
	uint16_t w = 0U;
	size_t i = 0U;

	while (str[i] != '\0') {
		uint16_t adv = char_advance_compact2x(str[i]);

		if ((uint16_t)(w + adv - 1U) > max_px) {
			str[i] = '\0';
			break;
		}
		w = (uint16_t)(w + adv);
		i++;
	}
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

		/* Measure how many characters fit within NOTIF_MAX_LINE_PX (151 px) */
		uint16_t w = 0U;
		size_t fit = 0U;
		size_t last_space = 0U;

		while (p[fit] != '\0' && (fit + 1U) < NOTIF_LINE_BUF_CAP) {
			uint16_t adv = char_advance_compact2x(p[fit]);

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

		if (p[fit] != '\0' && p[fit] != ' ' && last_space > 0U) {
			cut = last_space;
		}
		if (cut == 0U) {
			cut = 1U;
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

void notif_popup_show_ex(bool urgent, bool silent, const char *source,
			 const char *title, const char *body)
{
	const char *src_str = (source != NULL && source[0] != '\0')
		? source
		: (urgent ? "Phone Call" : "Notification");
	const char *ttl_str = (title != NULL && title[0] != '\0')
		? title
		: "Alert";

	copy_upper_clean(notif_source, sizeof(notif_source), src_str, strlen(src_str));
	clamp_compact2x_px(notif_source, 160U);
	copy_upper_clean(notif_title, sizeof(notif_title), ttl_str, strlen(ttl_str));
	clamp_compact2x_px(notif_title, 160U);
	wrap_body_text(body);

	notif_urgent = urgent;
	notif_active = true;
	notif_expire_ms = urgent ? 0 : (k_uptime_get() + (int64_t)NOTIF_AUTODISMISS_MS);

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

	char src[24] = "Notification";
	char ttl[24] = "Message";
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
	ui_draw_text_compact2x(8U, 27U, notif_source, LPM_WHITE, hdr_bg);

	/* 3. Sender / Title Band (y = 44..63, 2px divider at y = 64..65) */
	ui_draw_text_compact2x(8U, 47U, notif_title, LPM_BLACK, LPM_WHITE);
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

	/* 5. Word-Wrapped Scrollable Body (6 visible lines at x = 10, y = 69..168) */
	for (uint8_t slot = 0U; slot < NOTIF_VISIBLE_LINES; slot++) {
		uint8_t idx = (uint8_t)(notif_scroll_top + slot);

		if (idx >= notif_line_count) {
			break;
		}
		uint16_t ly = (uint16_t)(69U + (uint16_t)slot * 17U);

		ui_draw_text_compact2x(10U, ly, notif_lines[idx], LPM_BLACK, LPM_WHITE);
	}
}
