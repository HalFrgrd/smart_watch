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
