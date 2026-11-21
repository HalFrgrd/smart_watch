/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * JDI LPM013M126A 176x176 8-Color RGB Memory-In-Pixel (MIP) Display Driver
 *
 * Verified against JDI LPM013M126A Specification Ver.02:
 *   - FPC1 Pin 1 (SCLK)     = P2.06 (SPIM00)
 *   - FPC1 Pin 2 (SI)       = P2.08 (SPIM00)
 *   - FPC1 Pin 3 (SCS)      = P2.10 (Active HIGH CS)
 *   - FPC1 Pin 4 (EXTCOMIN) = GND
 *   - FPC1 Pin 5 (DISP)     = P1.13
 *   - FPC1 Pin 8 (EXTMODE)  = GND -> Serial COM polarity inversion via M1 (0x40)
 *
 *   - Single-line 3-bit RGB frame (70 bytes total, MSB-first, SPI Mode 0):
 *       Byte 0:     0x80 | (vcom ? 0x40 : 0x00)  [M0=1, M1=vcom, M2..M5=0, AG9..8=0]
 *       Byte 1:     line (1..176, natural MSB-first AG7..AG0 per Section 8)
 *       Bytes 2..67: 176 * 3 bits = 528 bits = 66 packed R,G,B bytes
 *       Bytes 68..69: 0x00, 0x00 (16 dummy clocks required by Section 6.1)
 */

#include "lpm013m126a.h"

#include <ctype.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/spi.h>
#include <hal/nrf_spim.h>

#define USER_NODE DT_PATH(zephyr_user)

/* Compile-time proof that SPIM00 (128 MHz base, prescaler 4..126) accepts DTS freq */
NRF_SPIM_FREQUENCY_STATIC_CHECK(NRF_SPIM00,
				DT_PROP(DT_NODELABEL(lpm013m126a_spi), spi_max_frequency));

/*
 * JDI Table 4.2 timing requirements (configured on lpm013m126a_spi in DTS):
 *   - fSCLK  = 1.00 MHz typ
 *   - tsSCS >= 6.0 us (8000 ns spi-cs-setup-delay-ns)
 *   - thSCS >= 2.0 us (4000 ns spi-cs-hold-delay-ns)
 *   - twSCSL >= 6.0 us (enforced via 8 us post-transfer guard)
 */
static const struct spi_dt_spec lcd_spi = SPI_DT_SPEC_GET(
	DT_NODELABEL(lpm013m126a_spi),
	SPI_OP_MODE_MASTER | SPI_WORD_SET(8) | SPI_TRANSFER_MSB);

static const struct gpio_dt_spec lcd_disp = GPIO_DT_SPEC_GET(USER_NODE, lcd_disp_gpios);

/* Compact 4bpp-packed (2 pixels per byte) shadow framebuffer = 15,488 bytes */
static uint8_t fb[LPM_HEIGHT][LPM_WIDTH / 2U];
static uint16_t rot_deg_cw = 90U; /* Default 90 deg CW for SmartWatch rev13 mounting */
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

	uint8_t c = color & 0x07U;
	uint8_t *slot = &fb[y][x >> 1];

	if ((x & 1U) == 0U) {
		*slot = (uint8_t)((*slot & 0x0FU) | (c << 4));
	} else {
		*slot = (uint8_t)((*slot & 0xF0U) | c);
	}
}

static inline uint8_t fb_get_px(uint16_t x, uint16_t y)
{
	uint8_t b = fb[y][x >> 1];

	return ((x & 1U) == 0U) ? ((b >> 4) & 0x07U) : (b & 0x07U);
}

void lpm_fb_clear(uint8_t color)
{
	uint8_t c = color & 0x07U;
	uint8_t packed = (uint8_t)((c << 4) | c);

	memset(fb, packed, sizeof(fb));
}

void lpm_fb_fill_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint8_t color)
{
	for (uint16_t row = y; row < (uint16_t)(y + h) && row < LPM_HEIGHT; row++) {
		for (uint16_t col = x; col < (uint16_t)(x + w) && col < LPM_WIDTH; col++) {
			fb_set_px(col, row, color);
		}
	}
}

/* Minimal crisp 5x7 uppercase/ASCII glyph table (32..90: ' ' through 'Z') */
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
};

static void draw_char(uint16_t x, uint16_t y, char ch, uint8_t fg, uint8_t bg, uint8_t scale)
{
	unsigned char uc = (unsigned char)toupper((unsigned char)ch);

	if (uc < 32U || uc > 90U) {
		uc = '?';
	}
	const uint8_t *glyph = font5x7[uc - 32U];

	for (uint8_t col = 0U; col < 6U; col++) {
		uint8_t bits = (col < 5U) ? glyph[col] : 0x00U;

		for (uint8_t row = 0U; row < 8U; row++) {
			uint8_t c = ((bits >> row) & 1U) ? fg : bg;

			for (uint8_t sy = 0U; sy < scale; sy++) {
				for (uint8_t sx = 0U; sx < scale; sx++) {
					fb_set_px((uint16_t)(x + col * scale + sx),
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

int lpm013m126a_clear(void)
{
	uint8_t tx[2];

	vcom_high = !vcom_high;
	tx[0] = (uint8_t)(0x20U | (vcom_high ? 0x40U : 0x00U)); /* M0=0, M1=vcom, M2=1 */
	tx[1] = 0x00U;

	const struct spi_buf buf = { .buf = tx, .len = sizeof(tx) };
	const struct spi_buf_set set = { .buffers = &buf, .count = 1U };
	int ret = spi_write_dt(&lcd_spi, &set);

	k_busy_wait(8U); /* JDI Table 4.2: twSCSL >= 6.0 us */
	return ret;
}

int lpm013m126a_toggle_vcom(void)
{
	if (!lcd_ready) {
		return -ENODEV;
	}
	uint8_t tx[2];

	vcom_high = !vcom_high;
	tx[0] = vcom_high ? 0x40U : 0x00U; /* M0=0, M1=vcom, M2=0 (No-Update Mode) */
	tx[1] = 0x00U;

	const struct spi_buf buf = { .buf = tx, .len = sizeof(tx) };
	const struct spi_buf_set set = { .buffers = &buf, .count = 1U };
	int ret = spi_write_dt(&lcd_spi, &set);

	k_busy_wait(8U); /* JDI Table 4.2: twSCSL >= 6.0 us */
	return ret;
}

int lpm013m126a_flush_fb(void)
{
	if (!lcd_ready) {
		return -ENODEV;
	}

	/* 2 header bytes + 66 packed 3-bit RGB bytes + 2 trailing dummy bytes = 70 bytes */
	uint8_t line_pkt[70];

	vcom_high = !vcom_high;
	line_pkt[0] = (uint8_t)(0x80U | (vcom_high ? 0x40U : 0x00U));
	line_pkt[68] = 0x00U;
	line_pkt[69] = 0x00U;

	const struct spi_buf buf = { .buf = line_pkt, .len = sizeof(line_pkt) };
	const struct spi_buf_set set = { .buffers = &buf, .count = 1U };

	for (uint16_t y = 0U; y < LPM_HEIGHT; y++) {
		line_pkt[1] = (uint8_t)(y + 1U); /* Gate line V1..V176 */
		memset(&line_pkt[2], 0, 66U);

		uint32_t bit_idx = 0U;

		for (uint16_t x = 0U; x < LPM_WIDTH; x++) {
			uint8_t rgb = fb_get_px(x, y);

			for (int b = 2; b >= 0; b--) {
				if ((rgb >> b) & 1U) {
					line_pkt[2U + (bit_idx >> 3)] |=
						(uint8_t)(1U << (7U - (bit_idx & 7U)));
				}
				bit_idx++;
			}
		}

		int ret = spi_write_dt(&lcd_spi, &set);

		k_busy_wait(8U); /* JDI Table 4.2: twSCSL >= 6.0 us */
		if (ret != 0) {
			return ret;
		}
	}

	return 0;
}

int lpm013m126a_init(void)
{
	if (!spi_is_ready_dt(&lcd_spi) || !gpio_is_ready_dt(&lcd_disp)) {
		return -ENODEV;
	}

	/* JDI Section 4.3 Power-On Sequence:
	 *   T2: DISP=L -> All Clear (>= 1 ms)
	 *   T3: DISP=H latch release (>= 30 us)
	 *   T4: Initial COM polarity frame (>= 30 us)
	 */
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
