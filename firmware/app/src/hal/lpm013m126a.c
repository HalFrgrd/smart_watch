/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * JDI LPM013M126A 176x176 8-Color RGB Memory-In-Pixel (MIP) Display HAL Driver
 *
 * Verified against JDI LPM013M126A Specification Ver.02:
 *   - FPC1 Pin 1 (SCLK)     = P2.06 (SPIM00 @ 2.00 MHz stock, selectable OC presets)
 *   - FPC1 Pin 2 (SI)       = P2.08 (SPIM00)
 *   - FPC1 Pin 3 (SCS)      = P2.10 (Active HIGH CS)
 *   - FPC1 Pin 4 (EXTCOMIN) = GND
 *   - FPC1 Pin 5 (DISP)     = P1.13
 *   - FPC1 Pin 8 (EXTMODE)  = GND -> Serial COM polarity inversion via M1 (0x40)
 *
 *   - Section 6.2 Multiple-Lines Update Mode (3bit-data mode, single EasyDMA burst):
 *       First dirty gate line y_0:
 *         Byte 0      : 0x80 | (vcom ? 0x40 : 0x00) [M0=1, M1=vcom, M2..M5=0, AG9..8=0]
 *         Byte 1      : y_0 + 1 (1..176, natural MSB-first AG7..AG0 per Section 8)
 *         Bytes 2..67 : 176 * 3 bits = 528 bits = 66 packed R,G,B bytes
 *       Each subsequent dirty gate line y_k:
 *         Byte +0     : 0x00 (6 dummy transfer clocks + AG9=0, AG8=0)
 *         Byte +1     : y_k + 1 (1..176)
 *         Bytes +2..67: 66 packed R,G,B bytes
 *       End of burst:
 *         Bytes +0..1 : 0x00, 0x00 (16 dummy clocks transfer period before SCS -> L)
 */

#include "hal/lpm013m126a.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/spi.h>
#include <zephyr/settings/settings.h>
#include <hal/nrf_spim.h>

#define USER_NODE          DT_PATH(zephyr_user)
#define LCD_SPI_SPEED_KEY  "sw/lcd_spi"

struct lpm_spi_speed_preset {
	uint32_t freq_hz;
	const char *label;
};

/*
 * All presets are valid nRF54L15 SPIM00 rates (128 MHz / even prescaler in [4..126],
 * passing nrfx_spim.c spim_frequency_valid_check(): (base % freq) < prescaler).
 */
static const struct lpm_spi_speed_preset lpm_spi_presets[LPM_SPI_SPEED_COUNT] = {
	[0] = { 2000000U, "2.0M" }, /* 128 MHz / 64 (JDI datasheet spec max) */
	[1] = { 2560000U, "2.5M" }, /* 128 MHz / 50 (2.56 MHz) */
	[2] = { 3047619U, "3.0M" }, /* 128 MHz / 42 (3.05 MHz) */
	[3] = { 4000000U, "4.0M" }, /* 128 MHz / 32 (4.00 MHz) */
	[4] = { 5333333U, "5.3M" }, /* 128 MHz / 24 (5.33 MHz) */
	[5] = { 6400000U, "6.4M" }, /* 128 MHz / 20 (6.40 MHz) */
	[6] = { 8000000U, "8.0M" }, /* 128 MHz / 16 (8.00 MHz) */
};

#define LPM_SPIM_ASSERT_VALID_FREQ(hz)                                                             \
	BUILD_ASSERT(                                                                              \
		(((uint32_t)NRF_SPIM_BASE_FREQUENCY_GET(NRF_SPIM00) % (uint32_t)(hz)) <            \
		 (uint32_t)NRF_SPIM_PRESCALER_CALCULATE(NRF_SPIM00, (hz))) &&                      \
		NRFX_IS_EVEN(NRF_SPIM_PRESCALER_CALCULATE(NRF_SPIM00, (hz))) &&                    \
		(NRF_SPIM_PRESCALER_CALCULATE(NRF_SPIM00, (hz)) >=                                 \
		 NRF_SPIM_PRESCALER_MIN_GET(NRF_SPIM00)) &&                                        \
		(NRF_SPIM_PRESCALER_CALCULATE(NRF_SPIM00, (hz)) <=                                 \
		 NRF_SPIM_PRESCALER_MAX_GET(NRF_SPIM00)) &&                                        \
		((uint32_t)(hz) <= (uint32_t)DT_PROP(DT_NODELABEL(spi00), max_frequency)),         \
		"SPIM00 frequency preset rejected by hardware prescaler rules")

LPM_SPIM_ASSERT_VALID_FREQ(DT_PROP(DT_NODELABEL(lpm013m126a_spi), spi_max_frequency));
LPM_SPIM_ASSERT_VALID_FREQ(2000000U);
LPM_SPIM_ASSERT_VALID_FREQ(2560000U);
LPM_SPIM_ASSERT_VALID_FREQ(3047619U);
LPM_SPIM_ASSERT_VALID_FREQ(4000000U);
LPM_SPIM_ASSERT_VALID_FREQ(5333333U);
LPM_SPIM_ASSERT_VALID_FREQ(6400000U);
LPM_SPIM_ASSERT_VALID_FREQ(8000000U);

static struct spi_dt_spec lcd_spi = SPI_DT_SPEC_GET(
	DT_NODELABEL(lpm013m126a_spi),
	SPI_OP_MODE_MASTER | SPI_WORD_SET(8) | SPI_TRANSFER_MSB);

static uint8_t spi_speed_idx;

static const struct gpio_dt_spec lcd_disp = GPIO_DT_SPEC_GET(USER_NODE, lcd_disp_gpios);

/* Mutex serializing SPIM00 transactions between ui_app flushes and VCOM keepalive work */
static K_MUTEX_DEFINE(lcd_spi_mutex);

/* Compact 4bpp-packed (2 pixels per byte) shadow + previous framebuffers (15,488 B each) */
static uint8_t fb[LPM_HEIGHT][LPM_WIDTH / 2U];
static uint8_t prev_fb[LPM_HEIGHT][LPM_WIDTH / 2U];
static bool prev_fb_valid;

/* Single-DMA Section 6.2 multi-line transmit buffer (max 176 * 68 + 2 = 11,970 B) */
static uint8_t dma_tx_buf[LPM_HEIGHT * 68U + 2U];

static uint16_t rot_deg_cw = 90U; /* Copper-verified 90 deg CW mounting on B.Cu */
static bool vcom_high;
static bool lcd_ready;

void lpm_set_rotation(uint16_t deg_cw)
{
	if (deg_cw == 0U || deg_cw == 90U || deg_cw == 180U || deg_cw == 270U) {
		rot_deg_cw = deg_cw;
	}
}

uint16_t lpm_get_rotation(void)
{
	return rot_deg_cw;
}

uint8_t lpm_get_spi_speed_idx(void)
{
	return spi_speed_idx;
}

uint32_t lpm_get_spi_freq_hz(void)
{
	return lpm_spi_presets[spi_speed_idx].freq_hz;
}

const char *lpm_get_spi_speed_label(uint8_t idx)
{
	if (idx >= LPM_SPI_SPEED_COUNT) {
		return "2.0M";
	}
	return lpm_spi_presets[idx].label;
}

int lpm_set_spi_speed_idx(uint8_t idx)
{
	if (idx >= LPM_SPI_SPEED_COUNT) {
		return -EINVAL;
	}

	(void)k_mutex_lock(&lcd_spi_mutex, K_FOREVER);
	spi_speed_idx = idx;
	lcd_spi.config.frequency = lpm_spi_presets[idx].freq_hz;
	/* Force full-frame flush on next redraw so visual stability at new clock is obvious */
	prev_fb_valid = false;
	(void)k_mutex_unlock(&lcd_spi_mutex);

	if (IS_ENABLED(CONFIG_SETTINGS)) {
		(void)settings_save_one(LCD_SPI_SPEED_KEY, &idx, sizeof(idx));
	}

	return 0;
}

uint8_t lpm_cycle_spi_speed(void)
{
	uint8_t next = (uint8_t)((spi_speed_idx + 1U) % LPM_SPI_SPEED_COUNT);

	(void)lpm_set_spi_speed_idx(next);
	return next;
}

static inline void fb_set_phys_px(uint16_t px, uint16_t py, uint8_t c)
{
	uint8_t *slot = &fb[py][px >> 1U];

	if ((px & 1U) == 0U) {
		*slot = (uint8_t)((*slot & 0x0FU) | (c << 4U));
	} else {
		*slot = (uint8_t)((*slot & 0xF0U) | c);
	}
}

static inline void fb_fill_phys_rect(uint16_t px0, uint16_t py0,
				     uint16_t px1, uint16_t py1, uint8_t c)
{
	uint8_t packed = (uint8_t)((c << 4U) | c);

	for (uint16_t py = py0; py < py1; py++) {
		uint16_t x0 = px0;
		uint16_t x1 = px1;

		if ((x0 & 1U) != 0U) {
			fb[py][x0 >> 1U] = (uint8_t)((fb[py][x0 >> 1U] & 0xF0U) | c);
			x0++;
		}
		if (x0 < x1 && (x1 & 1U) != 0U) {
			x1--;
			fb[py][x1 >> 1U] = (uint8_t)((fb[py][x1 >> 1U] & 0x0FU) | (c << 4U));
		}
		if (x0 < x1) {
			memset(&fb[py][x0 >> 1U], packed, (size_t)((x1 - x0) >> 1U));
		}
	}
}

static inline void fb_set_px(uint16_t lx, uint16_t ly, uint8_t color)
{
	if (lx >= LPM_WIDTH || ly >= LPM_HEIGHT) {
		return;
	}

	uint16_t x, y;

	switch (rot_deg_cw) {
	case 90U:
		x = (uint16_t)((LPM_WIDTH - 1U) - ly);
		y = lx;
		break;
	case 180U:
		x = (uint16_t)((LPM_WIDTH - 1U) - lx);
		y = (uint16_t)((LPM_HEIGHT - 1U) - ly);
		break;
	case 270U:
		x = ly;
		y = (uint16_t)((LPM_HEIGHT - 1U) - lx);
		break;
	default:
		x = lx;
		y = ly;
		break;
	}

	fb_set_phys_px(x, y, color & 0x07U);
}

void lpm_fb_set_pixel(uint16_t x, uint16_t y, uint8_t color)
{
	fb_set_px(x, y, color);
}

void lpm_fb_clear(uint8_t color)
{
	uint8_t c = color & 0x07U;
	uint8_t packed = (uint8_t)((c << 4U) | c);

	memset(fb, packed, sizeof(fb));
}

void lpm_fb_fill_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint8_t color)
{
	if (x >= LPM_WIDTH || y >= LPM_HEIGHT || w == 0U || h == 0U) {
		return;
	}
	uint16_t lx1 = (w > (uint16_t)(LPM_WIDTH - x)) ? LPM_WIDTH : (uint16_t)(x + w);
	uint16_t ly1 = (h > (uint16_t)(LPM_HEIGHT - y)) ? LPM_HEIGHT : (uint16_t)(y + h);
	uint16_t px0, py0, px1, py1;

	switch (rot_deg_cw) {
	case 90U:
		px0 = (uint16_t)(LPM_WIDTH - ly1);
		px1 = (uint16_t)(LPM_WIDTH - y);
		py0 = x;
		py1 = lx1;
		break;
	case 180U:
		px0 = (uint16_t)(LPM_WIDTH - lx1);
		px1 = (uint16_t)(LPM_WIDTH - x);
		py0 = (uint16_t)(LPM_HEIGHT - ly1);
		py1 = (uint16_t)(LPM_HEIGHT - y);
		break;
	case 270U:
		px0 = y;
		px1 = ly1;
		py0 = (uint16_t)(LPM_HEIGHT - lx1);
		py1 = (uint16_t)(LPM_HEIGHT - x);
		break;
	default:
		px0 = x;
		px1 = lx1;
		py0 = y;
		py1 = ly1;
		break;
	}

	fb_fill_phys_rect(px0, py0, px1, py1, color & 0x07U);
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
			fb_set_px((uint16_t)x, (uint16_t)y, color);
		}
		if ((x + 1) >= 0 && (x + 1) < (int)LPM_WIDTH && y >= 0 && y < (int)LPM_HEIGHT) {
			fb_set_px((uint16_t)(x + 1), (uint16_t)y, color);
		}
		if (x >= 0 && x < (int)LPM_WIDTH && (y + 1) >= 0 && (y + 1) < (int)LPM_HEIGHT) {
			fb_set_px((uint16_t)x, (uint16_t)(y + 1), color);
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

	int16_t ymin = y0;
	int16_t ymax = y0;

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
			int32_t ya = py[i];
			int32_t yb = py[j];
			int32_t xa = px[i];
			int32_t xb = px[j];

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
		if (xmin <= xmax) {
			lpm_fb_fill_rect((uint16_t)xmin, (uint16_t)y,
					 (uint16_t)(xmax - xmin + 1), 1U, color);
		}
	}
}

/* Crisp 5x7 uppercase/ASCII glyph table (32..90: ' ' through 'Z') */
static const uint8_t font5x7[][5] = {
	/* 32 ' ' */ {0x00, 0x00, 0x00, 0x00, 0x00},
	/* 33 '!' */ {0x00, 0x00, 0x5F, 0x00, 0x00},
	/* 34 '"' */ {0x00, 0x07, 0x00, 0x07, 0x00},
	/* 35 '#' */ {0x14, 0x7F, 0x14, 0x7F, 0x14},
	/* 36 '$' */ {0x24, 0x2A, 0x7F, 0x2A, 0x12},
	/* 37 '%' */ {0x23, 0x13, 0x08, 0x64, 0x62},
	/* 38 '&' */ {0x36, 0x49, 0x55, 0x22, 0x50},
	/* 39 ''' */ {0x00, 0x05, 0x03, 0x00, 0x00},
	/* 40 '(' */ {0x00, 0x1C, 0x22, 0x41, 0x00},
	/* 41 ')' */ {0x00, 0x41, 0x22, 0x1C, 0x00},
	/* 42 '*' */ {0x14, 0x08, 0x3E, 0x08, 0x14},
	/* 43 '+' */ {0x08, 0x08, 0x3E, 0x08, 0x08},
	/* 44 ',' */ {0x00, 0x50, 0x30, 0x00, 0x00},
	/* 45 '-' */ {0x08, 0x08, 0x08, 0x08, 0x08},
	/* 46 '.' */ {0x00, 0x60, 0x60, 0x00, 0x00},
	/* 47 '/' */ {0x20, 0x10, 0x08, 0x04, 0x02},
	/* 48 '0' */ {0x3E, 0x51, 0x49, 0x45, 0x3E},
	/* 49 '1' */ {0x00, 0x42, 0x7F, 0x40, 0x00},
	/* 50 '2' */ {0x42, 0x61, 0x51, 0x49, 0x46},
	/* 51 '3' */ {0x21, 0x41, 0x45, 0x4B, 0x31},
	/* 52 '4' */ {0x18, 0x14, 0x12, 0x7F, 0x10},
	/* 53 '5' */ {0x27, 0x45, 0x45, 0x45, 0x39},
	/* 54 '6' */ {0x3C, 0x4A, 0x49, 0x49, 0x30},
	/* 55 '7' */ {0x01, 0x71, 0x09, 0x05, 0x03},
	/* 56 '8' */ {0x36, 0x49, 0x49, 0x49, 0x36},
	/* 57 '9' */ {0x06, 0x49, 0x49, 0x29, 0x1E},
	/* 58 ':' */ {0x00, 0x36, 0x36, 0x00, 0x00},
	/* 59 ';' */ {0x00, 0x56, 0x36, 0x00, 0x00},
	/* 60 '<' */ {0x08, 0x14, 0x22, 0x41, 0x00},
	/* 61 '=' */ {0x14, 0x14, 0x14, 0x14, 0x14},
	/* 62 '>' */ {0x00, 0x41, 0x22, 0x14, 0x08},
	/* 63 '?' */ {0x02, 0x01, 0x51, 0x09, 0x06},
	/* 64 '@' */ {0x32, 0x49, 0x79, 0x41, 0x3E},
	/* 65 'A' */ {0x7E, 0x11, 0x11, 0x11, 0x7E},
	/* 66 'B' */ {0x7F, 0x49, 0x49, 0x49, 0x36},
	/* 67 'C' */ {0x3E, 0x41, 0x41, 0x41, 0x22},
	/* 68 'D' */ {0x7F, 0x41, 0x41, 0x22, 0x1C},
	/* 69 'E' */ {0x7F, 0x49, 0x49, 0x49, 0x41},
	/* 70 'F' */ {0x7F, 0x09, 0x09, 0x09, 0x01},
	/* 71 'G' */ {0x3E, 0x41, 0x49, 0x49, 0x7A},
	/* 72 'H' */ {0x7F, 0x08, 0x08, 0x08, 0x7F},
	/* 73 'I' */ {0x00, 0x41, 0x7F, 0x41, 0x00},
	/* 74 'J' */ {0x20, 0x40, 0x41, 0x3F, 0x01},
	/* 75 'K' */ {0x7F, 0x08, 0x14, 0x22, 0x41},
	/* 76 'L' */ {0x7F, 0x40, 0x40, 0x40, 0x40},
	/* 77 'M' */ {0x7F, 0x02, 0x0C, 0x02, 0x7F},
	/* 78 'N' */ {0x7F, 0x04, 0x08, 0x10, 0x7F},
	/* 79 'O' */ {0x3E, 0x41, 0x41, 0x41, 0x3E},
	/* 80 'P' */ {0x7F, 0x09, 0x09, 0x09, 0x06},
	/* 81 'Q' */ {0x3E, 0x41, 0x51, 0x21, 0x5E},
	/* 82 'R' */ {0x7F, 0x09, 0x19, 0x29, 0x46},
	/* 83 'S' */ {0x46, 0x49, 0x49, 0x49, 0x31},
	/* 84 'T' */ {0x01, 0x01, 0x7F, 0x01, 0x01},
	/* 85 'U' */ {0x3F, 0x40, 0x40, 0x40, 0x3F},
	/* 86 'V' */ {0x1F, 0x20, 0x40, 0x20, 0x1F},
	/* 87 'W' */ {0x3F, 0x40, 0x38, 0x40, 0x3F},
	/* 88 'X' */ {0x63, 0x14, 0x08, 0x14, 0x63},
	/* 89 'Y' */ {0x07, 0x08, 0x70, 0x08, 0x07},
	/* 90 'Z' */ {0x61, 0x51, 0x49, 0x45, 0x43},
	/* 91 '[' */ {0x00, 0x7F, 0x41, 0x41, 0x00},
	/* 92 '\' */ {0x02, 0x04, 0x08, 0x10, 0x20},
	/* 93 ']' */ {0x00, 0x41, 0x41, 0x7F, 0x00},
	/* 94 '^' */ {0x04, 0x02, 0x01, 0x02, 0x04},
	/* 95 '_' */ {0x40, 0x40, 0x40, 0x40, 0x40},
	/* 96 '`' */ {0x00, 0x01, 0x02, 0x04, 0x00},
	/* 97 'a' */ {0x20, 0x54, 0x54, 0x54, 0x78},
	/* 98 'b' */ {0x7F, 0x48, 0x44, 0x44, 0x38},
	/* 99 'c' */ {0x38, 0x44, 0x44, 0x44, 0x20},
	/* 100 'd' */ {0x38, 0x44, 0x44, 0x48, 0x7F},
	/* 101 'e' */ {0x38, 0x54, 0x54, 0x54, 0x18},
	/* 102 'f' */ {0x08, 0x7E, 0x09, 0x01, 0x02},
	/* 103 'g' */ {0x0C, 0x52, 0x52, 0x52, 0x3E},
	/* 104 'h' */ {0x7F, 0x08, 0x04, 0x04, 0x78},
	/* 105 'i' */ {0x00, 0x44, 0x7D, 0x40, 0x00},
	/* 106 'j' */ {0x20, 0x40, 0x44, 0x3D, 0x00},
	/* 107 'k' */ {0x7F, 0x10, 0x28, 0x44, 0x00},
	/* 108 'l' */ {0x00, 0x41, 0x7F, 0x40, 0x00},
	/* 109 'm' */ {0x7C, 0x04, 0x18, 0x04, 0x78},
	/* 110 'n' */ {0x7C, 0x08, 0x04, 0x04, 0x78},
	/* 111 'o' */ {0x38, 0x44, 0x44, 0x44, 0x38},
	/* 112 'p' */ {0x7C, 0x14, 0x14, 0x14, 0x08},
	/* 113 'q' */ {0x08, 0x14, 0x14, 0x18, 0x7C},
	/* 114 'r' */ {0x7C, 0x08, 0x04, 0x04, 0x08},
	/* 115 's' */ {0x48, 0x54, 0x54, 0x54, 0x20},
	/* 116 't' */ {0x04, 0x3F, 0x44, 0x40, 0x20},
	/* 117 'u' */ {0x3C, 0x40, 0x40, 0x20, 0x7C},
	/* 118 'v' */ {0x1C, 0x20, 0x40, 0x20, 0x1C},
	/* 119 'w' */ {0x3C, 0x40, 0x30, 0x40, 0x3C},
	/* 120 'x' */ {0x44, 0x28, 0x10, 0x28, 0x44},
	/* 121 'y' */ {0x0C, 0x50, 0x50, 0x50, 0x3C},
	/* 122 'z' */ {0x44, 0x64, 0x54, 0x4C, 0x44},
	/* 123 '{' */ {0x00, 0x08, 0x36, 0x41, 0x00},
	/* 124 '|' */ {0x00, 0x00, 0x7F, 0x00, 0x00},
	/* 125 '}' */ {0x00, 0x41, 0x36, 0x08, 0x00},
	/* 126 '~' */ {0x08, 0x04, 0x08, 0x10, 0x08},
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
		uint16_t px = (uint16_t)(x + col * scale);

		for (uint8_t row = 0U; row < 8U; row++) {
			uint8_t c = ((bits >> row) & 1U) ? fg : bg;
			uint16_t py = (uint16_t)(y + row * scale);

			if (scale == 1U) {
				fb_set_px(px, py, c);
			} else {
				lpm_fb_fill_rect(px, py, scale, scale, c);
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

static uint16_t compact2x_glyph_metrics(char ch, const uint8_t **glyph_out,
					uint8_t *start_col_out, uint8_t *num_cols_out)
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

	*glyph_out = font5x7[uc - 32U];
	*start_col_out = start_col;
	*num_cols_out = num_cols;
	return (uint16_t)(num_cols * 2U + ((num_cols == 5U) ? 1U : 2U));
}

void lpm_fb_draw_text_compact2x(uint16_t x, uint16_t y, const char *str, uint8_t fg, uint8_t bg)
{
	uint16_t cx = x;

	while (*str != '\0') {
		const uint8_t *glyph;
		uint8_t start_col, num_cols;
		char ch = *str++;
		uint16_t adv = compact2x_glyph_metrics(ch, &glyph, &start_col, &num_cols);

		if (cx + adv > LPM_WIDTH) {
			break;
		}
		(void)lpm_fb_draw_char_compact2x_clipped((int16_t)cx, y, 0, (int16_t)LPM_WIDTH,
							 ch, fg, bg);
		cx = (uint16_t)(cx + adv);
	}
}

uint16_t lpm_fb_draw_char_compact2x_clipped(int16_t x, uint16_t y,
					    int16_t clip_x0, int16_t clip_x1,
					    char ch, uint8_t fg, uint8_t bg)
{
	const uint8_t *glyph;
	uint8_t start_col, num_cols;
	uint16_t adv = compact2x_glyph_metrics(ch, &glyph, &start_col, &num_cols);

	if (x + (int16_t)adv <= clip_x0 || x >= clip_x1) {
		return adv;
	}

	for (uint8_t ci = 0U; ci < num_cols; ci++) {
		uint8_t bits = glyph[start_col + ci];
		int16_t px0 = (int16_t)(x + (int16_t)ci * 2);
		bool vis0 = (px0 >= clip_x0 && px0 < clip_x1);
		bool vis1 = ((px0 + 1) >= clip_x0 && (px0 + 1) < clip_x1);

		if (!vis0 && !vis1) {
			continue;
		}

		for (uint8_t row = 0U; row < 7U; row++) {
			uint8_t c = ((bits >> row) & 1U) ? fg : bg;
			uint16_t py0 = (uint16_t)(y + row * 2U);

			if (vis0 && vis1) {
				lpm_fb_fill_rect((uint16_t)px0, py0, 2U, 2U, c);
			} else if (vis0) {
				fb_set_px((uint16_t)px0, py0, c);
				fb_set_px((uint16_t)px0, (uint16_t)(py0 + 1U), c);
			} else {
				fb_set_px((uint16_t)(px0 + 1), py0, c);
				fb_set_px((uint16_t)(px0 + 1), (uint16_t)(py0 + 1U), c);
			}
		}
	}

	for (int16_t gx = (int16_t)(x + (int16_t)num_cols * 2); gx < (int16_t)(x + (int16_t)adv); gx++) {
		if (gx >= clip_x0 && gx < clip_x1) {
			lpm_fb_fill_rect((uint16_t)gx, y, 1U, 14U, bg);
		}
	}

	return adv;
}

/* Fast 8-pixel -> 24-bit (3-byte) MSB-first 3-bit RGB packer (22 iterations per 176-px line) */
static inline void pack_line_rgb3(uint8_t *dst, const uint8_t *src_row)
{
	for (uint32_t i = 0U; i < 22U; i++) {
		uint32_t b0 = src_row[0];
		uint32_t b1 = src_row[1];
		uint32_t b2 = src_row[2];
		uint32_t b3 = src_row[3];

		uint32_t w24 = (((b0 >> 4) & 7U) << 21) |
			       ((b0 & 7U) << 18) |
			       (((b1 >> 4) & 7U) << 15) |
			       ((b1 & 7U) << 12) |
			       (((b2 >> 4) & 7U) << 9) |
			       ((b2 & 7U) << 6) |
			       (((b3 >> 4) & 7U) << 3) |
			       (b3 & 7U);

		dst[0] = (uint8_t)(w24 >> 16);
		dst[1] = (uint8_t)(w24 >> 8);
		dst[2] = (uint8_t)w24;

		src_row += 4;
		dst += 3;
	}
}

static int clear_locked(void)
{
	uint8_t tx[2];

	prev_fb_valid = false;
	vcom_high = !vcom_high;
	tx[0] = (uint8_t)(0x20U | (vcom_high ? 0x40U : 0x00U)); /* M0=0, M1=vcom, M2=1 */
	tx[1] = 0x00U;

	const struct spi_buf buf = { .buf = tx, .len = sizeof(tx) };
	const struct spi_buf_set set = { .buffers = &buf, .count = 1U };
	int ret = spi_write_dt(&lcd_spi, &set);

	k_busy_wait(8U); /* JDI Table 4.2: twSCSL >= 6.0 us */
	return ret;
}

int lpm013m126a_clear(void)
{
	(void)k_mutex_lock(&lcd_spi_mutex, K_FOREVER);
	int ret = clear_locked();

	(void)k_mutex_unlock(&lcd_spi_mutex);
	return ret;
}

int lpm013m126a_toggle_vcom(void)
{
	if (!lcd_ready) {
		return -ENODEV;
	}

	/* If UI thread is mid-flush, skip redundant background VCOM toggle safely */
	if (k_mutex_lock(&lcd_spi_mutex, K_MSEC(5)) != 0) {
		return 0;
	}

	uint8_t tx[2];

	vcom_high = !vcom_high;
	tx[0] = vcom_high ? 0x40U : 0x00U; /* M0=0, M1=vcom, M2=0 (No-Update Mode) */
	tx[1] = 0x00U;

	const struct spi_buf buf = { .buf = tx, .len = sizeof(tx) };
	const struct spi_buf_set set = { .buffers = &buf, .count = 1U };
	int ret = spi_write_dt(&lcd_spi, &set);

	k_busy_wait(8U); /* JDI Table 4.2: twSCSL >= 6.0 us */
	(void)k_mutex_unlock(&lcd_spi_mutex);
	return ret;
}

int lpm013m126a_flush_dirty(bool flip_vcom, int *out_dirty_lines)
{
	if (!lcd_ready) {
		return -ENODEV;
	}

	(void)k_mutex_lock(&lcd_spi_mutex, K_FOREVER);

	if (flip_vcom) {
		vcom_high = !vcom_high;
	}

	size_t off = 0U;
	int dirty_lines = 0;

	for (uint16_t y = 0U; y < LPM_HEIGHT; y++) {
		if (prev_fb_valid && memcmp(fb[y], prev_fb[y], LPM_WIDTH / 2U) == 0) {
			continue;
		}

		if (dirty_lines == 0) {
			dma_tx_buf[off + 0U] = (uint8_t)(0x80U | (vcom_high ? 0x40U : 0x00U));
		} else {
			dma_tx_buf[off + 0U] = 0x00U; /* 6 dummy transfer clocks + AG9=0, AG8=0 */
		}
		dma_tx_buf[off + 1U] = (uint8_t)(y + 1U); /* Gate line V1..V176 */
		pack_line_rgb3(&dma_tx_buf[off + 2U], fb[y]);
		memcpy(prev_fb[y], fb[y], LPM_WIDTH / 2U);

		off += 68U;
		dirty_lines++;
	}

	prev_fb_valid = true;
	if (out_dirty_lines != NULL) {
		*out_dirty_lines = dirty_lines;
	}

	int ret = 0;

	if (dirty_lines == 0) {
		if (flip_vcom) {
			uint8_t tx[2] = { vcom_high ? 0x40U : 0x00U, 0x00U };
			const struct spi_buf buf = { .buf = tx, .len = sizeof(tx) };
			const struct spi_buf_set set = { .buffers = &buf, .count = 1U };

			ret = spi_write_dt(&lcd_spi, &set);
			k_busy_wait(8U);
		}
		(void)k_mutex_unlock(&lcd_spi_mutex);
		return ret;
	}

	/* 16 trailing dummy clocks required by JDI Section 6.2 before SCS drops LOW */
	dma_tx_buf[off + 0U] = 0x00U;
	dma_tx_buf[off + 1U] = 0x00U;
	off += 2U;

	const struct spi_buf buf = { .buf = dma_tx_buf, .len = off };
	const struct spi_buf_set set = { .buffers = &buf, .count = 1U };

	ret = spi_write_dt(&lcd_spi, &set);
	k_busy_wait(8U); /* JDI Table 4.2: twSCSL >= 6.0 us */

	(void)k_mutex_unlock(&lcd_spi_mutex);
	return ret;
}

int lpm013m126a_flush_fb(void)
{
	(void)k_mutex_lock(&lcd_spi_mutex, K_FOREVER);
	prev_fb_valid = false;
	(void)k_mutex_unlock(&lcd_spi_mutex);
	return lpm013m126a_flush_dirty(true, NULL);
}

int lpm013m126a_init(void)
{
	if (!spi_is_ready_dt(&lcd_spi) || !gpio_is_ready_dt(&lcd_disp)) {
		return -ENODEV;
	}

	spi_speed_idx = 0U;
	if (IS_ENABLED(CONFIG_SETTINGS)) {
		uint8_t saved_idx = 0U;

		if (settings_load_one(LCD_SPI_SPEED_KEY, &saved_idx, sizeof(saved_idx)) ==
			    (ssize_t)sizeof(saved_idx) &&
		    saved_idx < LPM_SPI_SPEED_COUNT) {
			spi_speed_idx = saved_idx;
		}
	}
	lcd_spi.config.frequency = lpm_spi_presets[spi_speed_idx].freq_hz;

	prev_fb_valid = false;

	int ret = gpio_pin_configure_dt(&lcd_disp, GPIO_OUTPUT_INACTIVE);

	if (ret != 0) {
		return ret;
	}

	ret = lpm013m126a_clear();
	if (ret != 0) {
		return ret;
	}
	k_msleep(2);

	ret = gpio_pin_set_dt(&lcd_disp, 1);
	if (ret != 0) {
		return ret;
	}
	k_busy_wait(100U); /* T3 >= 30 us */

	lcd_ready = true;
	(void)lpm013m126a_toggle_vcom();
	k_busy_wait(100U); /* T4 >= 30 us */
	return 0;
}
