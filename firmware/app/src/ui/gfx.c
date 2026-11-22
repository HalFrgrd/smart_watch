/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Custom 176x176 8-Color RGB111 MIP Graphics Engine Primitives
 */

#include "ui/gfx.h"
#include <zephyr/sys/util.h>

void gfx_clear(uint8_t color)
{
	lpm_fb_clear(color);
}

void gfx_fill_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint8_t color)
{
	lpm_fb_fill_rect(x, y, w, h, color);
}

void gfx_draw_hline(uint16_t x, uint16_t y, uint16_t w, uint8_t color)
{
	lpm_fb_fill_rect(x, y, w, 1U, color);
}

void gfx_draw_vline(uint16_t x, uint16_t y, uint16_t h, uint8_t color)
{
	lpm_fb_fill_rect(x, y, 1U, h, color);
}

void gfx_draw_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h,
		   uint16_t thickness, uint8_t color)
{
	if (w == 0U || h == 0U || thickness == 0U) {
		return;
	}
	lpm_fb_fill_rect(x, y, w, thickness, color);
	if (h > thickness) {
		lpm_fb_fill_rect(x, (uint16_t)(y + h - thickness), w, thickness, color);
	}
	lpm_fb_fill_rect(x, y, thickness, h, color);
	if (w > thickness) {
		lpm_fb_fill_rect((uint16_t)(x + w - thickness), y, thickness, h, color);
	}
}

void gfx_fill_chamfer_box(uint16_t x, uint16_t y, uint16_t w, uint16_t h,
			  uint8_t fill_color, uint8_t border_color)
{
	if (w < 4U || h < 4U) {
		lpm_fb_fill_rect(x, y, w, h, fill_color);
		return;
	}

	/* Interior fill */
	lpm_fb_fill_rect((uint16_t)(x + 1U), (uint16_t)(y + 1U),
			 (uint16_t)(w - 2U), (uint16_t)(h - 2U), fill_color);

	/* 1px chamfered border (clean 45-deg corners on binary MIP pixels) */
	lpm_fb_fill_rect((uint16_t)(x + 1U), y, (uint16_t)(w - 2U), 1U, border_color);
	lpm_fb_fill_rect((uint16_t)(x + 1U), (uint16_t)(y + h - 1U),
			 (uint16_t)(w - 2U), 1U, border_color);
	lpm_fb_fill_rect(x, (uint16_t)(y + 1U), 1U, (uint16_t)(h - 2U), border_color);
	lpm_fb_fill_rect((uint16_t)(x + w - 1U), (uint16_t)(y + 1U),
			 1U, (uint16_t)(h - 2U), border_color);
}

void gfx_draw_battery_icon(uint16_t x, uint16_t y, int soc_pct, bool charging)
{
	soc_pct = CLAMP(soc_pct, 0, 100);

	/* 20x11 body + 2x5 positive terminal nub (total 22x11 px) */
	gfx_draw_rect(x, y, 20U, 11U, 1U, LPM_BLACK);
	lpm_fb_fill_rect((uint16_t)(x + 1U), (uint16_t)(y + 1U), 18U, 9U, LPM_WHITE);
	lpm_fb_fill_rect((uint16_t)(x + 20U), (uint16_t)(y + 3U), 2U, 5U, LPM_BLACK);

	uint16_t fill_w = (uint16_t)((soc_pct * 16 + 50) / 100);

	if (soc_pct > 0 && fill_w == 0U) {
		fill_w = 1U;
	}

	uint8_t bar_color = LPM_GREEN;

	if (charging) {
		bar_color = LPM_CYAN;
	} else if (soc_pct <= 15) {
		bar_color = LPM_RED;
	} else if (soc_pct <= 30) {
		bar_color = LPM_YELLOW;
	}

	if (fill_w > 0U) {
		lpm_fb_fill_rect((uint16_t)(x + 2U), (uint16_t)(y + 2U), fill_w, 7U, bar_color);
	}
}

/* 21x12 px horizontal USB trident icon */
void gfx_draw_usb_icon(uint16_t x, uint16_t y, uint8_t color)
{
	static const uint8_t bitmap[12 * 3] = {
		0x00, 0x04, 0x00, /* Row 00: .............#....... */
		0x00, 0x7E, 0x00, /* Row 01: .........######...... */
		0x00, 0x84, 0x00, /* Row 02: ........#....#....... */
		0x71, 0x00, 0x20, /* Row 03: .###...#..........#.. */
		0xFA, 0x00, 0x30, /* Row 04: #####.#...........##. */
		0xFF, 0xFF, 0xF8, /* Row 05: ##################### */
		0xF8, 0x40, 0x30, /* Row 06: #####....#........##. */
		0x70, 0x20, 0x20, /* Row 07: .###......#.......#.. */
		0x00, 0x11, 0x00, /* Row 08: ...........#...#..... */
		0x00, 0x0F, 0x80, /* Row 09: ............#####.... */
		0x00, 0x01, 0x00, /* Row 10: ...............#..... */
		0x00, 0x00, 0x00  /* Row 11: ..................... */
	};

	for (uint16_t r = 0U; r < 12U; r++) {
		const uint8_t *row_bytes = &bitmap[r * 3U];

		for (uint16_t c = 0U; c < 21U; c++) {
			uint8_t byte = row_bytes[c >> 3U];
			uint8_t mask = (uint8_t)(0x80U >> (c & 7U));

			if ((byte & mask) != 0U) {
				lpm_fb_set_pixel((uint16_t)(x + c), (uint16_t)(y + r), color);
			}
		}
	}
}

void gfx_draw_scrollbar(uint16_t x, uint16_t y, uint16_t h,
			uint16_t item_idx, uint16_t item_count)
{
	if (item_count == 0U || h < 4U) {
		return;
	}
	if (item_idx >= item_count) {
		item_idx = (uint16_t)(item_count - 1U);
	}

	const uint16_t w = 4U;

	gfx_draw_rect(x, y, w, h, 1U, LPM_BLACK);

	uint16_t thumb_h = (uint16_t)(h / item_count);

	if (thumb_h < 8U) {
		thumb_h = 8U;
	}
	uint16_t max_travel = (h > thumb_h) ? (uint16_t)(h - thumb_h) : 0U;
	uint16_t thumb_y = (item_count > 1U)
		? (uint16_t)(y + ((uint32_t)item_idx * max_travel) / (uint32_t)(item_count - 1U))
		: y;

	if (item_idx == (uint16_t)(item_count - 1U)) {
		thumb_h = (uint16_t)((y + h) - thumb_y);
	}
	gfx_fill_rect(x, thumb_y, w, thumb_h, LPM_BLACK);
}
