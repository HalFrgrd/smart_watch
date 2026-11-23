/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Pixel-Exact Desktop Framebuffer Backend for JDI LPM013M126A (176x176 8-Color MIP)
 * Implements `hal/lpm013m126a.h` drawing API 1:1 with the embedded driver.
 */

#include "hal/lpm013m126a.h"
#include "sim_internal.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t fb_px[LPM_HEIGHT][LPM_WIDTH];
static uint16_t sim_rot_deg = 90U;

/* Realistic reflective JDI LPM013M126A Paper-White 8-color RGB111 palette */
static const uint32_t mip_palette_reflective[8] = {
	[LPM_BLACK]   = 0xFF1A1E24U, /* Deep charcoal-black ink */
	[LPM_BLUE]    = 0xFF2858B8U,
	[LPM_GREEN]   = 0xFF2E9E4BU,
	[LPM_CYAN]    = 0xFF3CB8C8U,
	[LPM_RED]     = 0xFFD03838U,
	[LPM_MAGENTA] = 0xFFB83CA8U,
	[LPM_YELLOW]  = 0xFFE6C832U,
	[LPM_WHITE]   = 0xFFECEFEAU, /* Crisp reflective paper-white */
};

/* Slightly cooler/brighter transmissive look when 5s white cutout backlight is ON */
static const uint32_t mip_palette_backlit[8] = {
	[LPM_BLACK]   = 0xFF141B26U,
	[LPM_BLUE]    = 0xFF3878FFU,
	[LPM_GREEN]   = 0xFF3AD060U,
	[LPM_CYAN]    = 0xFF56E4F8U,
	[LPM_RED]     = 0xFFF24848U,
	[LPM_MAGENTA] = 0xFFE052CCU,
	[LPM_YELLOW]  = 0xFFFFE44CU,
	[LPM_WHITE]   = 0xFFF2F8FFU,
};

int lpm013m126a_init(void)
{
	lpm_fb_clear(LPM_WHITE);
	return 0;
}

int lpm013m126a_clear(void)
{
	lpm_fb_clear(LPM_WHITE);
	return 0;
}

int lpm013m126a_toggle_vcom(void)
{
	return 0;
}

void lpm_set_rotation(uint16_t deg_cw)
{
	sim_rot_deg = deg_cw;
}

uint16_t lpm_get_rotation(void)
{
	return sim_rot_deg;
}

void lpm_fb_set_pixel(uint16_t x, uint16_t y, uint8_t color)
{
	if (x >= LPM_WIDTH || y >= LPM_HEIGHT) {
		return;
	}
	fb_px[y][x] = color & 0x07U;
}

void lpm_fb_clear(uint8_t color)
{
	memset(fb_px, color & 0x07U, sizeof(fb_px));
}

void lpm_fb_fill_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint8_t color)
{
	uint8_t c = color & 0x07U;

	for (uint16_t row = y; row < (uint16_t)(y + h) && row < LPM_HEIGHT; row++) {
		for (uint16_t col = x; col < (uint16_t)(x + w) && col < LPM_WIDTH; col++) {
			fb_px[row][col] = c;
		}
	}
}

void lpm_fb_draw_line_thick(int16_t x0, int16_t y0, int16_t x1, int16_t y1, uint8_t color)
{
	int dx = abs((int)x1 - (int)x0);
	int sx = (x0 < x1) ? 1 : -1;
	int dy = -abs((int)y1 - (int)y0);
	int sy = (y0 < y1) ? 1 : -1;
	int err = dx + dy;
	int x = (int)x0;
	int y = (int)y0;

	for (;;) {
		if (x >= 0 && x < (int)LPM_WIDTH && y >= 0 && y < (int)LPM_HEIGHT) {
			lpm_fb_set_pixel((uint16_t)x, (uint16_t)y, color);
		}
		if ((x + 1) >= 0 && (x + 1) < (int)LPM_WIDTH && y >= 0 && y < (int)LPM_HEIGHT) {
			lpm_fb_set_pixel((uint16_t)(x + 1), (uint16_t)y, color);
		}
		if (x >= 0 && x < (int)LPM_WIDTH && (y + 1) >= 0 && (y + 1) < (int)LPM_HEIGHT) {
			lpm_fb_set_pixel((uint16_t)x, (uint16_t)(y + 1), color);
		}
		if (x == (int)x1 && y == (int)y1) {
			break;
		}
		int e2 = 2 * err;

		if (e2 >= dy) {
			err += dy;
			x += sx;
		}
		if (e2 <= dx) {
			err += dx;
			y += sy;
		}
	}
}

void lpm_fb_fill_quad(int16_t x0, int16_t y0, int16_t x1, int16_t y1,
		      int16_t x2, int16_t y2, int16_t x3, int16_t y3, uint8_t color)
{
	const int16_t px[4] = { x0, x1, x2, x3 };
	const int16_t py[4] = { y0, y1, y2, y3 };

	int16_t ymin = y0, ymax = y0;

	for (int i = 1; i < 4; i++) {
		if (py[i] < ymin) {
			ymin = py[i];
		}
		if (py[i] > ymax) {
			ymax = py[i];
		}
	}
	if (ymax < 0 || ymin >= (int16_t)LPM_HEIGHT) {
		return;
	}
	if (ymin < 0) {
		ymin = 0;
	}
	if (ymax >= (int16_t)LPM_HEIGHT) {
		ymax = (int16_t)(LPM_HEIGHT - 1U);
	}

	for (int16_t y = ymin; y <= ymax; y++) {
		int32_t xmin = 32767;
		int32_t xmax = -32768;

		for (int i = 0; i < 4; i++) {
			int j = (i + 1) & 3;
			int32_t ya = py[i], yb = py[j];
			int32_t xa = px[i], xb = px[j];

			if (ya == yb) {
				if ((int32_t)y == ya) {
					int32_t lo = (xa < xb) ? xa : xb;
					int32_t hi = (xa > xb) ? xa : xb;

					if (lo < xmin) {
						xmin = lo;
					}
					if (hi > xmax) {
						xmax = hi;
					}
				}
			} else {
				int32_t ylo = (ya < yb) ? ya : yb;
				int32_t yhi = (ya > yb) ? ya : yb;

				if ((int32_t)y >= ylo && (int32_t)y <= yhi) {
					int32_t x_fp = (xa << 8) +
						(((int32_t)y - ya) * ((xb - xa) << 8)) / (yb - ya);
					int32_t xi = (x_fp + 128) >> 8;

					if (xi < xmin) {
						xmin = xi;
					}
					if (xi > xmax) {
						xmax = xi;
					}
				}
			}
		}

		if (xmin < 0) {
			xmin = 0;
		}
		if (xmax >= (int32_t)LPM_WIDTH) {
			xmax = (int32_t)LPM_WIDTH - 1;
		}
		for (int32_t x = xmin; x <= xmax; x++) {
			lpm_fb_set_pixel((uint16_t)x, (uint16_t)y, color);
		}
	}
}

/* Identical 5x7 ASCII glyph table as hal/lpm013m126a.c */
static const uint8_t font5x7[][5] = {
	{0x00, 0x00, 0x00, 0x00, 0x00}, {0x00, 0x00, 0x5F, 0x00, 0x00},
	{0x00, 0x07, 0x00, 0x07, 0x00}, {0x14, 0x7F, 0x14, 0x7F, 0x14},
	{0x24, 0x2A, 0x7F, 0x2A, 0x12}, {0x23, 0x13, 0x08, 0x64, 0x62},
	{0x36, 0x49, 0x55, 0x22, 0x50}, {0x00, 0x05, 0x03, 0x00, 0x00},
	{0x00, 0x1C, 0x22, 0x41, 0x00}, {0x00, 0x41, 0x22, 0x1C, 0x00},
	{0x14, 0x08, 0x3E, 0x08, 0x14}, {0x08, 0x08, 0x3E, 0x08, 0x08},
	{0x00, 0x50, 0x30, 0x00, 0x00}, {0x08, 0x08, 0x08, 0x08, 0x08},
	{0x00, 0x60, 0x60, 0x00, 0x00}, {0x20, 0x10, 0x08, 0x04, 0x02},
	{0x3E, 0x51, 0x49, 0x45, 0x3E}, {0x00, 0x42, 0x7F, 0x40, 0x00},
	{0x42, 0x61, 0x51, 0x49, 0x46}, {0x21, 0x41, 0x45, 0x4B, 0x31},
	{0x18, 0x14, 0x12, 0x7F, 0x10}, {0x27, 0x45, 0x45, 0x45, 0x39},
	{0x3C, 0x4A, 0x49, 0x49, 0x30}, {0x01, 0x71, 0x09, 0x05, 0x03},
	{0x36, 0x49, 0x49, 0x49, 0x36}, {0x06, 0x49, 0x49, 0x29, 0x1E},
	{0x00, 0x36, 0x36, 0x00, 0x00}, {0x00, 0x56, 0x36, 0x00, 0x00},
	{0x08, 0x14, 0x22, 0x41, 0x00}, {0x14, 0x14, 0x14, 0x14, 0x14},
	{0x00, 0x41, 0x22, 0x14, 0x08}, {0x02, 0x01, 0x51, 0x09, 0x06},
	{0x32, 0x49, 0x79, 0x41, 0x3E}, {0x7E, 0x11, 0x11, 0x11, 0x7E},
	{0x7F, 0x49, 0x49, 0x49, 0x36}, {0x3E, 0x41, 0x41, 0x41, 0x22},
	{0x7F, 0x41, 0x41, 0x22, 0x1C}, {0x7F, 0x49, 0x49, 0x49, 0x41},
	{0x7F, 0x09, 0x09, 0x09, 0x01}, {0x3E, 0x41, 0x49, 0x49, 0x7A},
	{0x7F, 0x08, 0x08, 0x08, 0x7F}, {0x00, 0x41, 0x7F, 0x41, 0x00},
	{0x20, 0x40, 0x41, 0x3F, 0x01}, {0x7F, 0x08, 0x14, 0x22, 0x41},
	{0x7F, 0x40, 0x40, 0x40, 0x40}, {0x7F, 0x02, 0x0C, 0x02, 0x7F},
	{0x7F, 0x04, 0x08, 0x10, 0x7F}, {0x3E, 0x41, 0x41, 0x41, 0x3E},
	{0x7F, 0x09, 0x09, 0x09, 0x06}, {0x3E, 0x41, 0x51, 0x21, 0x5E},
	{0x7F, 0x09, 0x19, 0x29, 0x46}, {0x46, 0x49, 0x49, 0x49, 0x31},
	{0x01, 0x01, 0x7F, 0x01, 0x01}, {0x3F, 0x40, 0x40, 0x40, 0x3F},
	{0x1F, 0x20, 0x40, 0x20, 0x1F}, {0x3F, 0x40, 0x38, 0x40, 0x3F},
	{0x63, 0x14, 0x08, 0x14, 0x63}, {0x07, 0x08, 0x70, 0x08, 0x07},
	{0x61, 0x51, 0x49, 0x45, 0x43},
	{0x00, 0x7F, 0x41, 0x41, 0x00}, {0x02, 0x04, 0x08, 0x10, 0x20},
	{0x00, 0x41, 0x41, 0x7F, 0x00}, {0x04, 0x02, 0x01, 0x02, 0x04},
	{0x40, 0x40, 0x40, 0x40, 0x40}, {0x00, 0x01, 0x02, 0x04, 0x00},
	{0x20, 0x54, 0x54, 0x54, 0x78}, {0x7F, 0x48, 0x44, 0x44, 0x38},
	{0x38, 0x44, 0x44, 0x44, 0x20}, {0x38, 0x44, 0x44, 0x48, 0x7F},
	{0x38, 0x54, 0x54, 0x54, 0x18}, {0x08, 0x7E, 0x09, 0x01, 0x02},
	{0x0C, 0x52, 0x52, 0x52, 0x3E}, {0x7F, 0x08, 0x04, 0x04, 0x78},
	{0x00, 0x44, 0x7D, 0x40, 0x00}, {0x20, 0x40, 0x44, 0x3D, 0x00},
	{0x7F, 0x10, 0x28, 0x44, 0x00}, {0x00, 0x41, 0x7F, 0x40, 0x00},
	{0x7C, 0x04, 0x18, 0x04, 0x78}, {0x7C, 0x08, 0x04, 0x04, 0x78},
	{0x38, 0x44, 0x44, 0x44, 0x38}, {0x7C, 0x14, 0x14, 0x14, 0x08},
	{0x08, 0x14, 0x14, 0x18, 0x7C}, {0x7C, 0x08, 0x04, 0x04, 0x08},
	{0x48, 0x54, 0x54, 0x54, 0x20}, {0x04, 0x3F, 0x44, 0x40, 0x20},
	{0x3C, 0x40, 0x40, 0x20, 0x7C}, {0x1C, 0x20, 0x40, 0x20, 0x1C},
	{0x3C, 0x40, 0x30, 0x40, 0x3C}, {0x44, 0x28, 0x10, 0x28, 0x44},
	{0x0C, 0x50, 0x50, 0x50, 0x3C}, {0x44, 0x64, 0x54, 0x4C, 0x44},
	{0x00, 0x08, 0x36, 0x41, 0x00}, {0x00, 0x00, 0x7F, 0x00, 0x00},
	{0x00, 0x41, 0x36, 0x08, 0x00}, {0x08, 0x04, 0x08, 0x10, 0x08},
};

static void draw_char(uint16_t x, uint16_t y, char ch, uint8_t fg, uint8_t bg, uint8_t scale)
{
	unsigned char uc = (unsigned char)ch;

	if (uc < 32U || uc > 126U) {
		uc = '?';
	}
	const uint8_t *glyph = font5x7[uc - 32U];

	for (uint8_t col = 0U; col < 6U; col++) {
		uint8_t bits = (col < 5U) ? glyph[col] : 0x00U;

		for (uint8_t row = 0U; row < 8U; row++) {
			uint8_t c = ((bits >> row) & 1U) ? fg : bg;

			for (uint8_t sy = 0U; sy < scale; sy++) {
				for (uint8_t sx = 0U; sx < scale; sx++) {
					lpm_fb_set_pixel((uint16_t)(x + col * scale + sx),
							 (uint16_t)(y + row * scale + sy), c);
				}
			}
		}
	}
}

void lpm_fb_draw_text(uint16_t x, uint16_t y, const char *str, uint8_t fg, uint8_t bg, uint8_t scale)
{
	if (scale == 0U) {
		scale = 1U;
	}
	uint16_t cx = x;

	while (*str != '\0') {
		if (cx + (6U * scale) > LPM_WIDTH) {
			break;
		}
		draw_char(cx, y, *str++, fg, bg, scale);
		cx = (uint16_t)(cx + 6U * scale);
	}
}

void lpm_fb_draw_text_compact2x(uint16_t x, uint16_t y, const char *str, uint8_t fg, uint8_t bg)
{
	uint16_t cx = x;

	while (*str != '\0') {
		unsigned char uc = (unsigned char)*str++;

		if (uc < 32U || uc > 126U) {
			uc = '?';
		}

		uint8_t start_col = 0U;
		uint8_t num_cols = 5U;

		if (uc == ':' || uc == '.') {
			start_col = 1U;
			num_cols = 2U;
		} else if (uc == ' ') {
			start_col = 0U;
			num_cols = 2U;
		}

		uint16_t adv = (uint16_t)(num_cols * 2U + ((num_cols == 5U) ? 1U : 2U));

		if (cx + adv > LPM_WIDTH) {
			break;
		}

		const uint8_t *glyph = font5x7[uc - 32U];

		for (uint8_t ci = 0U; ci < num_cols; ci++) {
			uint8_t bits = glyph[start_col + ci];

			for (uint8_t row = 0U; row < 7U; row++) {
				uint8_t c = ((bits >> row) & 1U) ? fg : bg;
				uint16_t px0 = (uint16_t)(cx + ci * 2U);
				uint16_t py0 = (uint16_t)(y + row * 2U);

				lpm_fb_set_pixel(px0, py0, c);
				lpm_fb_set_pixel((uint16_t)(px0 + 1U), py0, c);
				lpm_fb_set_pixel(px0, (uint16_t)(py0 + 1U), c);
				lpm_fb_set_pixel((uint16_t)(px0 + 1U), (uint16_t)(py0 + 1U), c);
			}
		}

		for (uint16_t gx = (uint16_t)(cx + num_cols * 2U); gx < (uint16_t)(cx + adv); gx++) {
			for (uint16_t gy = y; gy < (uint16_t)(y + 14U); gy++) {
				lpm_fb_set_pixel(gx, gy, bg);
			}
		}
		cx = (uint16_t)(cx + adv);
	}
}

uint16_t lpm_fb_draw_char_compact2x_clipped(int16_t x, uint16_t y,
					    int16_t clip_x0, int16_t clip_x1,
					    char ch, uint8_t fg, uint8_t bg)
{
	unsigned char uc = (unsigned char)ch;

	if (uc < 32U || uc > 126U) {
		uc = '?';
	}

	uint8_t start_col = 0U;
	uint8_t num_cols = 5U;

	if (uc == ':' || uc == '.') {
		start_col = 1U;
		num_cols = 2U;
	} else if (uc == ' ') {
		start_col = 0U;
		num_cols = 2U;
	}

	uint16_t adv = (uint16_t)(num_cols * 2U + ((num_cols == 5U) ? 1U : 2U));

	if (x + (int16_t)adv <= clip_x0 || x >= clip_x1) {
		return adv;
	}

	const uint8_t *glyph = font5x7[uc - 32U];

	for (uint8_t ci = 0U; ci < num_cols; ci++) {
		uint8_t bits = glyph[start_col + ci];
		int16_t px0 = (int16_t)(x + (int16_t)ci * 2);

		for (uint8_t row = 0U; row < 7U; row++) {
			uint8_t c = ((bits >> row) & 1U) ? fg : bg;
			uint16_t py0 = (uint16_t)(y + row * 2U);

			if (px0 >= clip_x0 && px0 < clip_x1) {
				lpm_fb_set_pixel((uint16_t)px0, py0, c);
				lpm_fb_set_pixel((uint16_t)px0, (uint16_t)(py0 + 1U), c);
			}
			if ((px0 + 1) >= clip_x0 && (px0 + 1) < clip_x1) {
				lpm_fb_set_pixel((uint16_t)(px0 + 1), py0, c);
				lpm_fb_set_pixel((uint16_t)(px0 + 1), (uint16_t)(py0 + 1U), c);
			}
		}
	}

	for (int16_t gx = (int16_t)(x + (int16_t)num_cols * 2); gx < (int16_t)(x + (int16_t)adv); gx++) {
		if (gx >= clip_x0 && gx < clip_x1) {
			for (uint16_t gy = y; gy < (uint16_t)(y + 14U); gy++) {
				lpm_fb_set_pixel((uint16_t)gx, gy, bg);
			}
		}
	}

	return adv;
}

int lpm013m126a_flush_fb(void)
{
	return 0;
}

int lpm013m126a_flush_dirty(bool flip_vcom, int *out_dirty_lines)
{
	(void)flip_vcom;
	if (out_dirty_lines != NULL) {
		*out_dirty_lines = LPM_HEIGHT;
	}
	return 0;
}

const uint8_t *sim_fb_raw_pixels(void)
{
	return &fb_px[0][0];
}

void sim_fb_to_argb8888(uint32_t *dst_argb, bool backlight_on, int light_level)
{
	(void)light_level;
	const uint32_t *pal = backlight_on ? mip_palette_backlit : mip_palette_reflective;

	for (uint16_t y = 0U; y < LPM_HEIGHT; y++) {
		for (uint16_t x = 0U; x < LPM_WIDTH; x++) {
			dst_argb[y * LPM_WIDTH + x] = pal[fb_px[y][x] & 0x07U];
		}
	}
}

int sim_fb_save_bmp(const char *path, int scale, bool backlight_on, int light_level)
{
	if (scale < 1) {
		scale = 1;
	}
	uint32_t argb[LPM_WIDTH * LPM_HEIGHT];

	sim_fb_to_argb8888(argb, backlight_on, light_level);

	int w = (int)LPM_WIDTH * scale;
	int h = (int)LPM_HEIGHT * scale;
	int row_stride = (w * 3 + 3) & ~3;
	uint32_t img_bytes = (uint32_t)(row_stride * h);
	uint32_t file_bytes = 54U + img_bytes;

	uint8_t hdr[54] = { 0 };

	hdr[0] = 'B';
	hdr[1] = 'M';
	hdr[2] = (uint8_t)(file_bytes & 0xFFU);
	hdr[3] = (uint8_t)((file_bytes >> 8) & 0xFFU);
	hdr[4] = (uint8_t)((file_bytes >> 16) & 0xFFU);
	hdr[5] = (uint8_t)((file_bytes >> 24) & 0xFFU);
	hdr[10] = 54U;
	hdr[14] = 40U;
	hdr[18] = (uint8_t)(w & 0xFF);
	hdr[19] = (uint8_t)((w >> 8) & 0xFF);
	hdr[22] = (uint8_t)(h & 0xFF);
	hdr[23] = (uint8_t)((h >> 8) & 0xFF);
	hdr[26] = 1U;
	hdr[28] = 24U;
	hdr[34] = (uint8_t)(img_bytes & 0xFFU);
	hdr[35] = (uint8_t)((img_bytes >> 8) & 0xFFU);
	hdr[36] = (uint8_t)((img_bytes >> 16) & 0xFFU);
	hdr[37] = (uint8_t)((img_bytes >> 24) & 0xFFU);

	FILE *f = fopen(path, "wb");

	if (f == NULL) {
		return -1;
	}
	fwrite(hdr, 1, sizeof(hdr), f);

	uint8_t *row_buf = (uint8_t *)calloc(1U, (size_t)row_stride);

	if (row_buf == NULL) {
		fclose(f);
		return -1;
	}

	/* BMP stores rows bottom-up */
	for (int sy = h - 1; sy >= 0; sy--) {
		int ly = sy / scale;

		for (int sx = 0; sx < w; sx++) {
			int lx = sx / scale;
			uint32_t c = argb[ly * (int)LPM_WIDTH + lx];

			row_buf[sx * 3 + 0] = (uint8_t)(c & 0xFFU);         /* B */
			row_buf[sx * 3 + 1] = (uint8_t)((c >> 8) & 0xFFU);  /* G */
			row_buf[sx * 3 + 2] = (uint8_t)((c >> 16) & 0xFFU); /* R */
		}
		fwrite(row_buf, 1, (size_t)row_stride, f);
	}

	free(row_buf);
	fclose(f);
	return 0;
}
