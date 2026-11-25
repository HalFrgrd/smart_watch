/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Datasheet-exact JDI LPM013M126A (176x176 3-bit 8-color RGB MIP) HAL Driver
 * for SmartWatch rev13 (EXTMODE = GND, EXTCOMIN = GND -> serial VCOM via M1 bit).
 *
 * Thread-safe SPI mutex serializes background 1 Hz / 50 Hz VCOM polarity toggles
 * against UI thread Section 6.2 dirty-line EasyDMA bursts.
 */

#ifndef SMARTWATCH_HAL_LPM013M126A_H_
#define SMARTWATCH_HAL_LPM013M126A_H_

#include <stdint.h>
#include <stdbool.h>

#define LPM_WIDTH  176U
#define LPM_HEIGHT 176U

/* 3-bit RGB Color Palette (Bit 2 = R, Bit 1 = G, Bit 0 = B) */
#define LPM_BLACK   0x0U
#define LPM_BLUE    0x1U
#define LPM_GREEN   0x2U
#define LPM_CYAN    0x3U
#define LPM_RED     0x4U
#define LPM_MAGENTA 0x5U
#define LPM_YELLOW  0x6U
#define LPM_WHITE   0x7U

int lpm013m126a_init(void);
int lpm013m126a_clear(void);
int lpm013m126a_toggle_vcom(void);

void lpm_set_rotation(uint16_t deg_cw);
uint16_t lpm_get_rotation(void);

/* Runtime selectable SPIM00 display clock presets (2.0 MHz stock .. 6.4 MHz OC) */
#define LPM_SPI_SPEED_COUNT 6U

uint8_t lpm_get_spi_speed_idx(void);
uint32_t lpm_get_spi_freq_hz(void);
const char *lpm_get_spi_speed_label(uint8_t idx);
int lpm_set_spi_speed_idx(uint8_t idx);
uint8_t lpm_cycle_spi_speed(void);

void lpm_fb_set_pixel(uint16_t x, uint16_t y, uint8_t color);
void lpm_fb_clear(uint8_t color);
void lpm_fb_fill_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint8_t color);
void lpm_fb_draw_line_thick(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint8_t color);
void lpm_fb_fill_quad(int16_t x0, int16_t y0, int16_t x1, int16_t y1,
		      int16_t x2, int16_t y2, int16_t x3, int16_t y3, uint8_t color);
void lpm_fb_draw_text(uint16_t x, uint16_t y, const char *str, uint8_t fg, uint8_t bg, uint8_t scale);
void lpm_fb_draw_text_compact2x(uint16_t x, uint16_t y, const char *str, uint8_t fg, uint8_t bg);
uint16_t lpm_fb_draw_char_compact2x_clipped(int16_t x, uint16_t y,
					    int16_t clip_x0, int16_t clip_x1,
					    char ch, uint8_t fg, uint8_t bg);

int lpm013m126a_flush_fb(void);
int lpm013m126a_flush_dirty(bool flip_vcom, int *out_dirty_lines);

#endif /* SMARTWATCH_HAL_LPM013M126A_H_ */
