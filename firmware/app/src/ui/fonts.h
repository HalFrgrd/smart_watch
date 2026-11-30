/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * MIP Typography & Full-Face-2 Style Blocky 56px Digital Watchface Numerals (`HH:MM`)
 */

#ifndef SMARTWATCH_UI_FONTS_H_
#define SMARTWATCH_UI_FONTS_H_

#include <stdint.h>

static inline uint16_t ui_char_advance_compact2x(char ch)
{
	return (ch == ':' || ch == '.' || ch == ' ') ? 6U : 11U;
}

uint16_t ui_text_width(const char *str, uint8_t scale);
uint16_t ui_text_width_compact2x(const char *str);
void ui_draw_text(uint16_t x, uint16_t y, const char *str,
		  uint8_t fg, uint8_t bg, uint8_t scale);
void ui_draw_text_centered(uint16_t y, const char *str,
			   uint8_t fg, uint8_t bg, uint8_t scale);
void ui_draw_text_compact2x(uint16_t x, uint16_t y, const char *str,
			    uint8_t fg, uint8_t bg);

/* Draws ultra-crisp 164x56 px blocky Full-Face-2 style `HH:MM` centered horizontally at `y` */
void ui_draw_clock_hhmm(uint16_t y, uint8_t hour, uint8_t min, uint8_t fg);

/* Medium-large 24x40 px blocky numerals ('0'..'9', '-', ':') for Sports HR readout */
uint16_t ui_big_num_width(const char *str);
void ui_draw_big_num(uint16_t x, uint16_t y, const char *str, uint8_t fg);

#endif /* SMARTWATCH_UI_FONTS_H_ */
