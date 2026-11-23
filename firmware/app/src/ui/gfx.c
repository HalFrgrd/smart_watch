/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Custom 176x176 8-Color RGB111 MIP Graphics Engine Primitives
 */

#include "ui/gfx.h"
#include <zephyr/kernel.h>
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
	if (thickness * 2U >= w || thickness * 2U >= h) {
		lpm_fb_fill_rect(x, y, w, h, color);
		return;
	}
	uint16_t side_h = (uint16_t)(h - 2U * thickness);

	lpm_fb_fill_rect(x, y, w, thickness, color);
	lpm_fb_fill_rect(x, (uint16_t)(y + h - thickness), w, thickness, color);
	lpm_fb_fill_rect(x, (uint16_t)(y + thickness), thickness, side_h, color);
	lpm_fb_fill_rect((uint16_t)(x + w - thickness), (uint16_t)(y + thickness),
			 thickness, side_h, color);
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

	/* 26x15 body + 2x7 positive terminal nub (total 28x15 px) */
	gfx_draw_rect(x, y, 26U, 15U, 1U, LPM_BLACK);
	lpm_fb_fill_rect((uint16_t)(x + 1U), (uint16_t)(y + 1U), 24U, 13U, LPM_WHITE);
	lpm_fb_fill_rect((uint16_t)(x + 26U), (uint16_t)(y + 4U), 2U, 7U, LPM_BLACK);

	const uint16_t inner_x = (uint16_t)(x + 2U);
	const uint16_t inner_y = (uint16_t)(y + 2U);
	const uint16_t inner_w = 22U;
	const uint16_t inner_h = 11U;

	uint16_t fill_w = (uint16_t)((soc_pct * (int)inner_w + 50) / 100);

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
		lpm_fb_fill_rect(inner_x, inner_y, fill_w, inner_h, bar_color);
	}

	if (charging) {
		/*
		 * Animated energy particles streaming left -> right across the 22x11 interior:
		 * bright white glints over the cyan fill, crisp blue-headed cyan streaks over white.
		 */
		static const struct {
			uint8_t y_off;    /* 0..10 vertical lane */
			uint8_t phase;    /* starting X phase */
			uint8_t period;   /* wrap length (> 22 for natural spacing) */
			uint8_t speed_x2; /* half-pixels per 75 ms frame */
			uint8_t len;      /* horizontal streak length (1..3 px) */
			uint8_t h;        /* vertical thickness (1..2 px) */
		} particles[] = {
			{ 0U, 21U, 29U, 2U, 1U, 1U },
			{ 1U,  0U, 26U, 2U, 2U, 1U },
			{ 2U, 16U, 25U, 3U, 1U, 1U },
			{ 3U,  8U, 28U, 3U, 2U, 2U },
			{ 5U,  3U, 24U, 4U, 3U, 1U },
			{ 6U, 19U, 27U, 2U, 2U, 2U },
			{ 8U, 12U, 26U, 3U, 2U, 1U },
			{ 9U,  1U, 23U, 4U, 2U, 1U },
			{ 10U, 9U, 28U, 2U, 1U, 1U },
		};

		uint32_t tick = (uint32_t)(k_uptime_get() / 75LL);

		for (size_t i = 0U; i < ARRAY_SIZE(particles); i++) {
			uint32_t travel = (tick * (uint32_t)particles[i].speed_x2) / 2U;
			int32_t head_x = (int32_t)((travel + particles[i].phase) %
						   particles[i].period) - 1;

			for (uint8_t k = 0U; k < particles[i].len; k++) {
				int32_t px_off = head_x - (int32_t)k;

				if (px_off < 0 || px_off >= (int32_t)inner_w) {
					continue;
				}
				bool in_fill = ((uint16_t)px_off < fill_w);
				uint8_t col = in_fill
					? LPM_WHITE
					: ((k == 0U) ? LPM_BLUE : LPM_CYAN);

				for (uint8_t dy = 0U; dy < particles[i].h; dy++) {
					uint16_t py_off = (uint16_t)(particles[i].y_off + dy);

					if (py_off < inner_h) {
						lpm_fb_set_pixel(
							(uint16_t)(inner_x + (uint16_t)px_off),
							(uint16_t)(inner_y + py_off),
							col);
					}
				}
			}
		}
	}
}

/* 21x12 px horizontal USB trident icon (21 MSB-aligned bits per row) */
void gfx_draw_usb_icon(uint16_t x, uint16_t y, uint8_t color)
{
	static const uint32_t rows[12] = {
		0x000400U, /* Row 00: .............#....... */
		0x007E00U, /* Row 01: .........######...... */
		0x008400U, /* Row 02: ........#....#....... */
		0x710020U, /* Row 03: .###...#..........#.. */
		0xFA0030U, /* Row 04: #####.#...........##. */
		0xFFFFF8U, /* Row 05: ##################### */
		0xF84030U, /* Row 06: #####....#........##. */
		0x702020U, /* Row 07: .###......#.......#.. */
		0x001100U, /* Row 08: ...........#...#..... */
		0x000F80U, /* Row 09: ............#####.... */
		0x000100U, /* Row 10: ...............#..... */
		0x000000U, /* Row 11: ..................... */
	};

	for (uint16_t r = 0U; r < 12U; r++) {
		uint32_t bits = rows[r];

		if (bits == 0U) {
			continue;
		}
		for (uint16_t c = 0U; c < 21U; c++) {
			if ((bits & (0x800000U >> c)) != 0U) {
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
