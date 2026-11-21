/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * MIP Typography & Beveled 52px Digital Watchface Numerals (`HH:MM`)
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
		char ch = *str++;

		if (ch == ':' || ch == '.' || ch == ' ') {
			w = (uint16_t)(w + 6U);
		} else {
			w = (uint16_t)(w + 11U);
		}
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
 * Chunky Retro-Blocky Pebble-Style Clock Numerals (8x11 pixel grid @ 4x scale = 32x44 px)
 *
 * Thick 3-block vertical pillars (12 px), 2-block horizontal bars (8 px), crisp 1-block
 * outer corner chamfers, and zero diagonal 7-segment cuts — engineered for maximum
 * reflective contrast on the 176x176 JDI LPM013M126A MIP display.
 */
static const uint8_t pebble_digits_8x11[10][11] = {
	/* 0 */ {
		0x7EU, /* .######. */
		0xFFU, /* ######## */
		0xE7U, /* ###..### */
		0xE7U, /* ###..### */
		0xE7U, /* ###..### */
		0xE7U, /* ###..### */
		0xE7U, /* ###..### */
		0xE7U, /* ###..### */
		0xE7U, /* ###..### */
		0xFFU, /* ######## */
		0x7EU, /* .######. */
	},
	/* 1 */ {
		0x3CU, /* ..####.. */
		0x7CU, /* .#####.. */
		0xFCU, /* ######.. */
		0x1CU, /* ...###.. */
		0x1CU, /* ...###.. */
		0x1CU, /* ...###.. */
		0x1CU, /* ...###.. */
		0x1CU, /* ...###.. */
		0x1CU, /* ...###.. */
		0xFFU, /* ######## */
		0xFFU, /* ######## */
	},
	/* 2 */ {
		0x7EU, /* .######. */
		0xFFU, /* ######## */
		0x07U, /* .....### */
		0x07U, /* .....### */
		0x7FU, /* .####### */
		0xFFU, /* ######## */
		0xE0U, /* ###..... */
		0xE0U, /* ###..... */
		0xE0U, /* ###..... */
		0xFFU, /* ######## */
		0xFFU, /* ######## */
	},
	/* 3 */ {
		0x7EU, /* .######. */
		0xFFU, /* ######## */
		0x07U, /* .....### */
		0x07U, /* .....### */
		0x3FU, /* ..###### */
		0x3FU, /* ..###### */
		0x07U, /* .....### */
		0x07U, /* .....### */
		0x07U, /* .....### */
		0xFFU, /* ######## */
		0x7EU, /* .######. */
	},
	/* 4 */ {
		0xE7U, /* ###..### */
		0xE7U, /* ###..### */
		0xE7U, /* ###..### */
		0xE7U, /* ###..### */
		0xFFU, /* ######## */
		0xFFU, /* ######## */
		0x07U, /* .....### */
		0x07U, /* .....### */
		0x07U, /* .....### */
		0x07U, /* .....### */
		0x07U, /* .....### */
	},
	/* 5 */ {
		0xFFU, /* ######## */
		0xFFU, /* ######## */
		0xE0U, /* ###..... */
		0xE0U, /* ###..... */
		0xFEU, /* #######. */
		0xFFU, /* ######## */
		0x07U, /* .....### */
		0x07U, /* .....### */
		0x07U, /* .....### */
		0xFFU, /* ######## */
		0x7EU, /* .######. */
	},
	/* 6 */ {
		0xE0U, /* ###..... */
		0xE0U, /* ###..... */
		0xE0U, /* ###..... */
		0xE0U, /* ###..... */
		0xFEU, /* #######. */
		0xFFU, /* ######## */
		0xE7U, /* ###..### */
		0xE7U, /* ###..### */
		0xE7U, /* ###..### */
		0xFFU, /* ######## */
		0x7EU, /* .######. */
	},
	/* 7 */ {
		0xFFU, /* ######## */
		0xFFU, /* ######## */
		0x07U, /* .....### */
		0x07U, /* .....### */
		0x07U, /* .....### */
		0x0EU, /* ....###. */
		0x0EU, /* ....###. */
		0x1CU, /* ...###.. */
		0x1CU, /* ...###.. */
		0x1CU, /* ...###.. */
		0x1CU, /* ...###.. */
	},
	/* 8 */ {
		0x7EU, /* .######. */
		0xFFU, /* ######## */
		0xE7U, /* ###..### */
		0xE7U, /* ###..### */
		0x7EU, /* .######. */
		0xFFU, /* ######## */
		0xE7U, /* ###..### */
		0xE7U, /* ###..### */
		0xE7U, /* ###..### */
		0xFFU, /* ######## */
		0x7EU, /* .######. */
	},
	/* 9 */ {
		0x7EU, /* .######. */
		0xFFU, /* ######## */
		0xE7U, /* ###..### */
		0xE7U, /* ###..### */
		0xFFU, /* ######## */
		0x7FU, /* .####### */
		0x07U, /* .....### */
		0x07U, /* .....### */
		0x07U, /* .....### */
		0x07U, /* .....### */
		0x07U, /* .....### */
	},
};

static void draw_pebble_digit_32x44(uint16_t x, uint16_t y, uint8_t digit, uint8_t fg)
{
	const uint8_t *rows = pebble_digits_8x11[digit % 10U];

	for (uint16_t r = 0U; r < 11U; r++) {
		uint8_t bits = rows[r];

		for (uint16_t c = 0U; c < 8U; c++) {
			if ((bits & (0x80U >> c)) != 0U) {
				lpm_fb_fill_rect((uint16_t)(x + c * 4U),
						 (uint16_t)(y + r * 4U),
						 4U, 4U, fg);
			}
		}
	}
}

void ui_draw_clock_hhmm(uint16_t y, uint8_t hour, uint8_t min, uint8_t fg)
{
	/*
	 * Total width: 32 + 5 + 32 + 5 + 8 (:) + 5 + 32 + 5 + 32 = 156 px
	 * Centered on 176 px -> x0 = 10 px
	 */
	const uint16_t x0 = 10U;

	draw_pebble_digit_32x44(x0, y, (uint8_t)((hour / 10U) % 10U), fg);
	draw_pebble_digit_32x44((uint16_t)(x0 + 37U), y, (uint8_t)(hour % 10U), fg);

	/* Crisp 8x8 px square colon dots */
	lpm_fb_fill_rect((uint16_t)(x0 + 74U), (uint16_t)(y + 10U), 8U, 8U, fg);
	lpm_fb_fill_rect((uint16_t)(x0 + 74U), (uint16_t)(y + 26U), 8U, 8U, fg);

	draw_pebble_digit_32x44((uint16_t)(x0 + 87U), y, (uint8_t)((min / 10U) % 10U), fg);
	draw_pebble_digit_32x44((uint16_t)(x0 + 124U), y, (uint8_t)(min % 10U), fg);
}

void ui_draw_pebble_two_digits(uint16_t x, uint16_t y, uint8_t val, uint8_t fg)
{
	draw_pebble_digit_32x44(x, y, (uint8_t)((val / 10U) % 10U), fg);
	draw_pebble_digit_32x44((uint16_t)(x + 38U), y, (uint8_t)(val % 10U), fg);
}
