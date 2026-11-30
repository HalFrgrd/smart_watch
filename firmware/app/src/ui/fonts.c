/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * MIP Typography & Chunky 44px Pebble-Style Digital Watchface Numerals (`HH:MM`)
 */

#include "ui/fonts.h"
#include "hal/lpm013m126a.h"

#include <string.h>

uint16_t ui_text_width(const char *str, uint8_t scale)
{
	if (str == NULL) {
		return 0U;
	}
	if (scale == 0U) {
		scale = 1U;
	}
	size_t n = strlen(str);

	if (n == 0U) {
		return 0U;
	}
	return (uint16_t)(n * 6U * scale - scale);
}

uint16_t ui_text_width_compact2x(const char *str)
{
	if (str == NULL) {
		return 0U;
	}
	uint16_t w = 0U;

	while (*str != '\0') {
		w = (uint16_t)(w + ui_char_advance_compact2x(*str++));
	}
	return (w > 0U) ? (uint16_t)(w - 1U) : 0U;
}

void ui_draw_text(uint16_t x, uint16_t y, const char *str,
		  uint8_t fg, uint8_t bg, uint8_t scale)
{
	lpm_fb_draw_text(x, y, str, fg, bg, scale);
}

void ui_draw_text_centered(uint16_t y, const char *str,
			   uint8_t fg, uint8_t bg, uint8_t scale)
{
	uint16_t w = ui_text_width(str, scale);
	uint16_t x = (w < LPM_WIDTH) ? (uint16_t)((LPM_WIDTH - w) / 2U) : 0U;

	lpm_fb_draw_text(x, y, str, fg, bg, scale);
}

void ui_draw_text_compact2x(uint16_t x, uint16_t y, const char *str,
			    uint8_t fg, uint8_t bg)
{
	lpm_fb_draw_text_compact2x(x, y, str, fg, bg);
}

/*
 * Ultra-Blocky Full-Face-2 Inspired Clock Numerals (35x56 px per digit, 3 px slits)
 *
 * Built from solid horizontal/vertical rectangular slabs separated by crisp 3 px
 * negative-space slits (17 + 3 + 16 + 3 + 17 = 56 px tall; 10 + 15 + 10 = 35 px wide,
 * centered 16 + 3 + 16 = 35 px for 0/4/7). Drawn purely with additive `fg` rectangles
 * so digits never touch and work cleanly on any background color.
 */
static void draw_block_digit_35x56(uint16_t x, uint16_t y, uint8_t digit, uint8_t fg)
{
	/*
	 * Heavy 35x56 px Blocky Numerals (6 px horizontal slits, 7 px vertical slits):
	 * Vertical slabs: 15 + 6 + 14 + 6 + 15 = 56 px; Horizontal: 14 + 7 + 14 = 35 px.
	 */
	switch (digit % 10U) {
	case 0U:
		/* Full block with centered 7x26 vertical slit */
		lpm_fb_fill_rect(x, y, 35U, 15U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 15U), 14U, 26U, fg);
		lpm_fb_fill_rect((uint16_t)(x + 21U), (uint16_t)(y + 15U), 14U, 26U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 41U), 35U, 15U, fg);
		break;
	case 1U:
		/* Heavy serif '1': top-left flag, thick center shaft, full-width base */
		lpm_fb_fill_rect(x, y, 25U, 15U, fg);
		lpm_fb_fill_rect((uint16_t)(x + 10U), (uint16_t)(y + 15U), 15U, 26U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 41U), 35U, 15U, fg);
		break;
	case 2U:
		/* Upper slit from left, lower slit from right */
		lpm_fb_fill_rect(x, y, 35U, 15U, fg);
		lpm_fb_fill_rect((uint16_t)(x + 25U), (uint16_t)(y + 15U), 10U, 6U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 21U), 35U, 14U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 35U), 10U, 6U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 41U), 35U, 15U, fg);
		break;
	case 3U:
		/* Both upper and lower slits from left */
		lpm_fb_fill_rect(x, y, 35U, 15U, fg);
		lpm_fb_fill_rect((uint16_t)(x + 25U), (uint16_t)(y + 15U), 10U, 6U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 21U), 35U, 14U, fg);
		lpm_fb_fill_rect((uint16_t)(x + 25U), (uint16_t)(y + 35U), 10U, 6U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 41U), 35U, 15U, fg);
		break;
	case 4U:
		/* Split upper arms, full middle crossbar, heavy lower-right leg */
		lpm_fb_fill_rect(x, y, 14U, 21U, fg);
		lpm_fb_fill_rect((uint16_t)(x + 21U), y, 14U, 21U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 21U), 35U, 14U, fg);
		lpm_fb_fill_rect((uint16_t)(x + 21U), (uint16_t)(y + 35U), 14U, 21U, fg);
		break;
	case 5U:
		/* Upper slit from right, lower slit from left */
		lpm_fb_fill_rect(x, y, 35U, 15U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 15U), 10U, 6U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 21U), 35U, 14U, fg);
		lpm_fb_fill_rect((uint16_t)(x + 25U), (uint16_t)(y + 35U), 10U, 6U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 41U), 35U, 15U, fg);
		break;
	case 6U:
		/* Upper slit from right, lower centered slit (closed bottom loop) */
		lpm_fb_fill_rect(x, y, 35U, 15U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 15U), 10U, 6U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 21U), 35U, 14U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 35U), 10U, 6U, fg);
		lpm_fb_fill_rect((uint16_t)(x + 25U), (uint16_t)(y + 35U), 10U, 6U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 41U), 35U, 15U, fg);
		break;
	case 7U:
		/* Full heavy top bar + heavy right vertical stem */
		lpm_fb_fill_rect(x, y, 35U, 15U, fg);
		lpm_fb_fill_rect((uint16_t)(x + 21U), (uint16_t)(y + 15U), 14U, 41U, fg);
		break;
	case 8U:
		/* Full block with two centered horizontal slits */
		lpm_fb_fill_rect(x, y, 35U, 15U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 15U), 10U, 6U, fg);
		lpm_fb_fill_rect((uint16_t)(x + 25U), (uint16_t)(y + 15U), 10U, 6U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 21U), 35U, 14U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 35U), 10U, 6U, fg);
		lpm_fb_fill_rect((uint16_t)(x + 25U), (uint16_t)(y + 35U), 10U, 6U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 41U), 35U, 15U, fg);
		break;
	case 9U:
		/* Upper centered slit (closed top loop), lower slit from left */
		lpm_fb_fill_rect(x, y, 35U, 15U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 15U), 10U, 6U, fg);
		lpm_fb_fill_rect((uint16_t)(x + 25U), (uint16_t)(y + 15U), 10U, 6U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 21U), 35U, 14U, fg);
		lpm_fb_fill_rect((uint16_t)(x + 25U), (uint16_t)(y + 35U), 10U, 6U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 41U), 35U, 15U, fg);
		break;
	}
}

void ui_draw_clock_hhmm(uint16_t y, uint8_t hour, uint8_t min, uint8_t fg)
{
	/*
	 * Total width: 35 + 4 + 35 + 5 + 6 (:) + 5 + 35 + 4 + 35 = 164 px
	 * Centered on 176 px -> x0 = 6 px (flush with the 164 px bottom divider)
	 */
	const uint16_t x0 = 6U;

	draw_block_digit_35x56(x0, y, (uint8_t)((hour / 10U) % 10U), fg);
	draw_block_digit_35x56((uint16_t)(x0 + 39U), y, (uint8_t)(hour % 10U), fg);

	/* Crisp 6x8 px rectangular colon blocks, vertically symmetric at y+14 & y+34 */
	lpm_fb_fill_rect((uint16_t)(x0 + 79U), (uint16_t)(y + 14U), 6U, 8U, fg);
	lpm_fb_fill_rect((uint16_t)(x0 + 79U), (uint16_t)(y + 34U), 6U, 8U, fg);

	draw_block_digit_35x56((uint16_t)(x0 + 90U), y, (uint8_t)((min / 10U) % 10U), fg);
	draw_block_digit_35x56((uint16_t)(x0 + 129U), y, (uint8_t)(min % 10U), fg);
}

/*
 * Medium-Large 24x40 px Blocky Numerals (matching Full-Face-2 aesthetic, 4 px slits)
 * Vertical slabs: 11 + 4 + 10 + 4 + 11 = 40 px; Horizontal: 10 + 4 + 10 = 24 px.
 */
static void draw_block_digit_24x40(uint16_t x, uint16_t y, uint8_t digit, uint8_t fg)
{
	switch (digit % 10U) {
	case 0U:
		lpm_fb_fill_rect(x, y, 24U, 11U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 11U), 10U, 18U, fg);
		lpm_fb_fill_rect((uint16_t)(x + 14U), (uint16_t)(y + 11U), 10U, 18U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 29U), 24U, 11U, fg);
		break;
	case 1U:
		lpm_fb_fill_rect(x, y, 17U, 11U, fg);
		lpm_fb_fill_rect((uint16_t)(x + 7U), (uint16_t)(y + 11U), 10U, 18U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 29U), 24U, 11U, fg);
		break;
	case 2U:
		lpm_fb_fill_rect(x, y, 24U, 11U, fg);
		lpm_fb_fill_rect((uint16_t)(x + 17U), (uint16_t)(y + 11U), 7U, 4U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 15U), 24U, 10U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 25U), 7U, 4U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 29U), 24U, 11U, fg);
		break;
	case 3U:
		lpm_fb_fill_rect(x, y, 24U, 11U, fg);
		lpm_fb_fill_rect((uint16_t)(x + 17U), (uint16_t)(y + 11U), 7U, 4U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 15U), 24U, 10U, fg);
		lpm_fb_fill_rect((uint16_t)(x + 17U), (uint16_t)(y + 25U), 7U, 4U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 29U), 24U, 11U, fg);
		break;
	case 4U:
		lpm_fb_fill_rect(x, y, 10U, 15U, fg);
		lpm_fb_fill_rect((uint16_t)(x + 14U), y, 10U, 15U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 15U), 24U, 10U, fg);
		lpm_fb_fill_rect((uint16_t)(x + 14U), (uint16_t)(y + 25U), 10U, 15U, fg);
		break;
	case 5U:
		lpm_fb_fill_rect(x, y, 24U, 11U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 11U), 7U, 4U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 15U), 24U, 10U, fg);
		lpm_fb_fill_rect((uint16_t)(x + 17U), (uint16_t)(y + 25U), 7U, 4U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 29U), 24U, 11U, fg);
		break;
	case 6U:
		lpm_fb_fill_rect(x, y, 24U, 11U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 11U), 7U, 4U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 15U), 24U, 10U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 25U), 7U, 4U, fg);
		lpm_fb_fill_rect((uint16_t)(x + 17U), (uint16_t)(y + 25U), 7U, 4U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 29U), 24U, 11U, fg);
		break;
	case 7U:
		lpm_fb_fill_rect(x, y, 24U, 11U, fg);
		lpm_fb_fill_rect((uint16_t)(x + 14U), (uint16_t)(y + 11U), 10U, 29U, fg);
		break;
	case 8U:
		lpm_fb_fill_rect(x, y, 24U, 11U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 11U), 7U, 4U, fg);
		lpm_fb_fill_rect((uint16_t)(x + 17U), (uint16_t)(y + 11U), 7U, 4U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 15U), 24U, 10U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 25U), 7U, 4U, fg);
		lpm_fb_fill_rect((uint16_t)(x + 17U), (uint16_t)(y + 25U), 7U, 4U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 29U), 24U, 11U, fg);
		break;
	case 9U:
		lpm_fb_fill_rect(x, y, 24U, 11U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 11U), 7U, 4U, fg);
		lpm_fb_fill_rect((uint16_t)(x + 17U), (uint16_t)(y + 11U), 7U, 4U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 15U), 24U, 10U, fg);
		lpm_fb_fill_rect((uint16_t)(x + 17U), (uint16_t)(y + 25U), 7U, 4U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 29U), 24U, 11U, fg);
		break;
	}
}

static uint16_t big_num_char_width(char ch)
{
	if (ch == ':') {
		return 5U;
	}
	if (ch == ' ') {
		return 10U;
	}
	return 24U;
}

uint16_t ui_big_num_width(const char *str)
{
	if (str == NULL || str[0] == '\0') {
		return 0U;
	}
	uint16_t w = 0U;

	while (*str != '\0') {
		w = (uint16_t)(w + big_num_char_width(*str));
		str++;
		if (*str != '\0') {
			w = (uint16_t)(w + 4U);
		}
	}
	return w;
}

void ui_draw_big_num(uint16_t x, uint16_t y, const char *str, uint8_t fg)
{
	if (str == NULL) {
		return;
	}
	uint16_t cx = x;

	while (*str != '\0') {
		char ch = *str++;

		if (ch >= '0' && ch <= '9') {
			draw_block_digit_24x40(cx, y, (uint8_t)(ch - '0'), fg);
		} else if (ch == '-') {
			lpm_fb_fill_rect((uint16_t)(cx + 2U), (uint16_t)(y + 16U), 20U, 8U, fg);
		} else if (ch == ':') {
			lpm_fb_fill_rect(cx, (uint16_t)(y + 10U), 5U, 6U, fg);
			lpm_fb_fill_rect(cx, (uint16_t)(y + 24U), 5U, 6U, fg);
		}
		cx = (uint16_t)(cx + big_num_char_width(ch) + 4U);
	}
}
