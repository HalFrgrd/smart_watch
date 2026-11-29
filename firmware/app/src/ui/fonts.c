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
	switch (digit % 10U) {
	case 0U:
		/* Full block with centered 3x22 vertical slit */
		lpm_fb_fill_rect(x, y, 35U, 17U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 17U), 16U, 22U, fg);
		lpm_fb_fill_rect((uint16_t)(x + 19U), (uint16_t)(y + 17U), 16U, 22U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 39U), 35U, 17U, fg);
		break;
	case 1U:
		/* Heavy serif '1': top-left flag, thick center shaft, full-width base */
		lpm_fb_fill_rect(x, y, 25U, 17U, fg);
		lpm_fb_fill_rect((uint16_t)(x + 10U), (uint16_t)(y + 17U), 15U, 22U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 39U), 35U, 17U, fg);
		break;
	case 2U:
		/* Upper slit from left, lower slit from right */
		lpm_fb_fill_rect(x, y, 35U, 17U, fg);
		lpm_fb_fill_rect((uint16_t)(x + 25U), (uint16_t)(y + 17U), 10U, 3U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 20U), 35U, 16U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 36U), 10U, 3U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 39U), 35U, 17U, fg);
		break;
	case 3U:
		/* Both upper and lower slits from left */
		lpm_fb_fill_rect(x, y, 35U, 17U, fg);
		lpm_fb_fill_rect((uint16_t)(x + 25U), (uint16_t)(y + 17U), 10U, 3U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 20U), 35U, 16U, fg);
		lpm_fb_fill_rect((uint16_t)(x + 25U), (uint16_t)(y + 36U), 10U, 3U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 39U), 35U, 17U, fg);
		break;
	case 4U:
		/* Split upper arms, full middle crossbar, heavy lower-right leg */
		lpm_fb_fill_rect(x, y, 16U, 20U, fg);
		lpm_fb_fill_rect((uint16_t)(x + 19U), y, 16U, 20U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 20U), 35U, 16U, fg);
		lpm_fb_fill_rect((uint16_t)(x + 19U), (uint16_t)(y + 36U), 16U, 20U, fg);
		break;
	case 5U:
		/* Upper slit from right, lower slit from left */
		lpm_fb_fill_rect(x, y, 35U, 17U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 17U), 10U, 3U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 20U), 35U, 16U, fg);
		lpm_fb_fill_rect((uint16_t)(x + 25U), (uint16_t)(y + 36U), 10U, 3U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 39U), 35U, 17U, fg);
		break;
	case 6U:
		/* Upper slit from right, lower centered slit (closed bottom loop) */
		lpm_fb_fill_rect(x, y, 35U, 17U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 17U), 10U, 3U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 20U), 35U, 16U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 36U), 10U, 3U, fg);
		lpm_fb_fill_rect((uint16_t)(x + 25U), (uint16_t)(y + 36U), 10U, 3U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 39U), 35U, 17U, fg);
		break;
	case 7U:
		/* Full heavy top bar + heavy right vertical stem */
		lpm_fb_fill_rect(x, y, 35U, 17U, fg);
		lpm_fb_fill_rect((uint16_t)(x + 19U), (uint16_t)(y + 17U), 16U, 39U, fg);
		break;
	case 8U:
		/* Full block with two centered horizontal slits */
		lpm_fb_fill_rect(x, y, 35U, 17U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 17U), 10U, 3U, fg);
		lpm_fb_fill_rect((uint16_t)(x + 25U), (uint16_t)(y + 17U), 10U, 3U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 20U), 35U, 16U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 36U), 10U, 3U, fg);
		lpm_fb_fill_rect((uint16_t)(x + 25U), (uint16_t)(y + 36U), 10U, 3U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 39U), 35U, 17U, fg);
		break;
	case 9U:
		/* Upper centered slit (closed top loop), lower slit from left */
		lpm_fb_fill_rect(x, y, 35U, 17U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 17U), 10U, 3U, fg);
		lpm_fb_fill_rect((uint16_t)(x + 25U), (uint16_t)(y + 17U), 10U, 3U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 20U), 35U, 16U, fg);
		lpm_fb_fill_rect((uint16_t)(x + 25U), (uint16_t)(y + 36U), 10U, 3U, fg);
		lpm_fb_fill_rect(x, (uint16_t)(y + 39U), 35U, 17U, fg);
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
