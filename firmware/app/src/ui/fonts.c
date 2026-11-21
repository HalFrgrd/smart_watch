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
 * Beveled 7-Segment Watchface Digit Geometry (30 x 52 px per digit, stroke T = 7 px):
 *   Segments bitmask:
 *     bit 0 = A (top)
 *     bit 1 = B (top-right)
 *     bit 2 = C (bottom-right)
 *     bit 3 = D (bottom)
 *     bit 4 = E (bottom-left)
 *     bit 5 = F (top-left)
 *     bit 6 = G (middle)
 *
 * Rendered via `lpm_fb_fill_quad()` with 1px inter-segment miter gaps for razor-sharp
 * Casio/MIP reflective contrast.
 */
static const uint8_t seg7_digits[10] = {
	0x3FU, /* 0: A B C D E F   */
	0x06U, /* 1:   B C         */
	0x5BU, /* 2: A B   D E   G */
	0x4FU, /* 3: A B C D     G */
	0x66U, /* 4:   B C     F G */
	0x6DU, /* 5: A   C D   F G */
	0x7DU, /* 6: A   C D E F G */
	0x07U, /* 7: A B C         */
	0x7FU, /* 8: A B C D E F G */
	0x6FU, /* 9: A B C D   F G */
};

static void draw_digit_30x52(int16_t x, int16_t y, uint8_t digit, uint8_t fg)
{
	const int16_t w = 30;
	const int16_t h = 52;
	const int16_t ym = 26;
	const int16_t t = 7;

	uint8_t mask = seg7_digits[digit % 10U];

	/* A: Top horizontal */
	if ((mask & (1U << 0)) != 0U) {
		lpm_fb_fill_quad((int16_t)(x + 2), y,
				 (int16_t)(x + w - 3), y,
				 (int16_t)(x + w - 2 - t), (int16_t)(y + t - 1),
				 (int16_t)(x + 1 + t), (int16_t)(y + t - 1),
				 fg);
	}
	/* D: Bottom horizontal */
	if ((mask & (1U << 3)) != 0U) {
		lpm_fb_fill_quad((int16_t)(x + 1 + t), (int16_t)(y + h - t),
				 (int16_t)(x + w - 2 - t), (int16_t)(y + h - t),
				 (int16_t)(x + w - 3), (int16_t)(y + h - 1),
				 (int16_t)(x + 2), (int16_t)(y + h - 1),
				 fg);
	}
	/* G: Middle horizontal hexagon (two halves meeting at center) */
	if ((mask & (1U << 6)) != 0U) {
		int16_t my = (int16_t)(y + ym);

		lpm_fb_fill_quad((int16_t)(x + 3), my,
				 (int16_t)(x + 6), (int16_t)(my - 3),
				 (int16_t)(x + w - 7), (int16_t)(my - 3),
				 (int16_t)(x + w - 4), my,
				 fg);
		lpm_fb_fill_quad((int16_t)(x + 3), my,
				 (int16_t)(x + w - 4), my,
				 (int16_t)(x + w - 7), (int16_t)(my + 3),
				 (int16_t)(x + 6), (int16_t)(my + 3),
				 fg);
	}
	/* F: Top-left vertical */
	if ((mask & (1U << 5)) != 0U) {
		lpm_fb_fill_quad(x, (int16_t)(y + 2),
				 (int16_t)(x + t - 1), (int16_t)(y + 1 + t),
				 (int16_t)(x + t - 1), (int16_t)(y + ym - 4),
				 x, (int16_t)(y + ym - 1),
				 fg);
	}
	/* B: Top-right vertical */
	if ((mask & (1U << 1)) != 0U) {
		lpm_fb_fill_quad((int16_t)(x + w - 1), (int16_t)(y + 2),
				 (int16_t)(x + w - 1), (int16_t)(y + ym - 1),
				 (int16_t)(x + w - t), (int16_t)(y + ym - 4),
				 (int16_t)(x + w - t), (int16_t)(y + 1 + t),
				 fg);
	}
	/* E: Bottom-left vertical */
	if ((mask & (1U << 4)) != 0U) {
		lpm_fb_fill_quad(x, (int16_t)(y + ym + 1),
				 (int16_t)(x + t - 1), (int16_t)(y + ym + 4),
				 (int16_t)(x + t - 1), (int16_t)(y + h - 2 - t),
				 x, (int16_t)(y + h - 3),
				 fg);
	}
	/* C: Bottom-right vertical */
	if ((mask & (1U << 2)) != 0U) {
		lpm_fb_fill_quad((int16_t)(x + w - 1), (int16_t)(y + ym + 1),
				 (int16_t)(x + w - 1), (int16_t)(y + h - 3),
				 (int16_t)(x + w - t), (int16_t)(y + h - 2 - t),
				 (int16_t)(x + w - t), (int16_t)(y + ym + 4),
				 fg);
	}
}

void ui_draw_clock_hhmm(uint16_t y, uint8_t hour, uint8_t min, uint8_t fg)
{
	/*
	 * Total width: 30 + 6 + 30 + 7 + 8 + 7 + 30 + 6 + 30 = 154 px
	 * Centered on 176 px -> x0 = 11 px
	 */
	const int16_t x0 = 11;
	const int16_t iy = (int16_t)y;

	draw_digit_30x52(x0, iy, (uint8_t)((hour / 10U) % 10U), fg);
	draw_digit_30x52((int16_t)(x0 + 36), iy, (uint8_t)(hour % 10U), fg);

	/* Crisp 8x8 px square colon dots */
	lpm_fb_fill_rect((uint16_t)(x0 + 73), (uint16_t)(y + 13U), 8U, 8U, fg);
	lpm_fb_fill_rect((uint16_t)(x0 + 73), (uint16_t)(y + 31U), 8U, 8U, fg);

	draw_digit_30x52((int16_t)(x0 + 88), iy, (uint8_t)((min / 10U) % 10U), fg);
	draw_digit_30x52((int16_t)(x0 + 124), iy, (uint8_t)(min % 10U), fg);
}
