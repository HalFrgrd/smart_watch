/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * MIP Typography & Beveled 52px Digital Watchface Numerals (`HH:MM`)
 */

#ifndef SMARTWATCH_UI_FONTS_H_
#define SMARTWATCH_UI_FONTS_H_

#include <stdint.h>

uint16_t ui_text_width(const char *str, uint8_t scale);
uint16_t ui_text_width_compact2x(const char *str);
void ui_draw_text(uint16_t x, uint16_t y, const char *str,
		  uint8_t fg, uint8_t bg, uint8_t scale);
void ui_draw_text_centered(uint16_t y, const char *str,
			   uint8_t fg, uint8_t bg, uint8_t scale);
void ui_draw_text_compact2x(uint16_t x, uint16_t y, const char *str,
			    uint8_t fg, uint8_t bg);

/* Draws ultra-crisp 156x44 px chunky Pebble-style `HH:MM` centered horizontally at `y` */
void ui_draw_clock_hhmm(uint16_t y, uint8_t hour, uint8_t min, uint8_t fg);

/* Draws 2 chunky Pebble-style digits (`00..99`, 70x44 px) at `(x, y)` */
void ui_draw_pebble_two_digits(uint16_t x, uint16_t y, uint8_t val, uint8_t fg);

#endif /* SMARTWATCH_UI_FONTS_H_ */
