/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Custom 176x176 8-Color RGB111 MIP Graphics Engine Primitives
 */

#ifndef SMARTWATCH_UI_GFX_H_
#define SMARTWATCH_UI_GFX_H_

#include <stdbool.h>
#include <stdint.h>
#include "hal/lpm013m126a.h"

void gfx_clear(uint8_t color);
void gfx_fill_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint8_t color);
void gfx_draw_hline(uint16_t x, uint16_t y, uint16_t w, uint8_t color);
void gfx_draw_vline(uint16_t x, uint16_t y, uint16_t h, uint8_t color);
void gfx_draw_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h,
		   uint16_t thickness, uint8_t color);
void gfx_fill_chamfer_box(uint16_t x, uint16_t y, uint16_t w, uint16_t h,
			  uint8_t fill_color, uint8_t border_color);
void gfx_draw_battery_icon(uint16_t x, uint16_t y, int soc_pct, bool charging);
void gfx_draw_usb_icon(uint16_t x, uint16_t y, uint8_t color);
void gfx_draw_scrollbar(uint16_t x, uint16_t y, uint16_t h,
			uint16_t item_idx, uint16_t item_count);

#endif /* SMARTWATCH_UI_GFX_H_ */
