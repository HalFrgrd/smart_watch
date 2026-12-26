/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Night Deep Sleep Moon Phase Screen (`144x144` 1-bpp dithered bitmap + small HH:MM)
 *
 * Portable across both Zephyr RTOS (`__ZEPHYR__`) and the host SDL2 simulator.
 */

#include "ui/night_moon_view.h"
#include "hal/lpm013m126a.h"
#include "managers/flash_log.h"
#include "managers/time_mgr.h"
#include "ui/fonts.h"
#include "ui/gfx.h"

#include <stdio.h>
#include <string.h>

#if defined(__ZEPHYR__)
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
static K_MUTEX_DEFINE(moon_mutex);
static void moon_save_work_fn(struct k_work *work);
static K_WORK_DEFINE(moon_save_work, moon_save_work_fn);
#define MOON_LOCK()   (void)k_mutex_lock(&moon_mutex, K_FOREVER)
#define MOON_UNLOCK() (void)k_mutex_unlock(&moon_mutex)
#else
#define MOON_LOCK()   do { } while (0)
#define MOON_UNLOCK() do { } while (0)
#endif

#define MOON_ORIGIN_X ((LPM_WIDTH - NIGHT_MOON_W) / 2U) /* 16 */
#define MOON_ORIGIN_Y 6U                                /* y = 6..149 */
#define MOON_TIME_Y   155U                              /* y = 155..168 (scale 2 = 14 px) */

static uint8_t moon_active_buf[NIGHT_MOON_BYTES];
static uint8_t moon_rx_buf[NIGHT_MOON_BYTES];
static bool moon_valid;
static uint32_t moon_yyyymmdd;
static uint16_t moon_rx_expected_row;

#if defined(__ZEPHYR__)
static uint8_t moon_save_scratch[NIGHT_MOON_BYTES];

static void moon_save_work_fn(struct k_work *work)
{
	ARG_UNUSED(work);

	bool have = false;
	uint32_t date_val = 0U;

	MOON_LOCK();
	if (moon_valid) {
		memcpy(moon_save_scratch, moon_active_buf, NIGHT_MOON_BYTES);
		date_val = moon_yyyymmdd;
		have = true;
	}
	MOON_UNLOCK();

	if (have) {
		(void)flash_log_save_moon_bitmap(moon_save_scratch, NIGHT_MOON_BYTES, date_val);
	}
}
#endif

static uint32_t current_yyyymmdd(void)
{
	struct watch_time_msg now;

	time_mgr_get_now(&now);
	return (uint32_t)now.year * 10000U + (uint32_t)now.month * 100U + (uint32_t)now.mday;
}

void night_moon_view_on_flash_log_ready(void)
{
	uint32_t loaded_date = 0U;

	MOON_LOCK();
	if (!moon_valid) {
		if (flash_log_load_moon_bitmap(moon_active_buf, NIGHT_MOON_BYTES, &loaded_date)) {
			moon_valid = true;
			moon_yyyymmdd = loaded_date;
		}
	}
	MOON_UNLOCK();
}

bool night_moon_view_handle_chunk(const uint8_t *data, size_t len)
{
	if (data == NULL || len < (4U + NIGHT_MOON_ROW_BYTES)) {
		return false;
	}
	if (data[0] != 'M' || data[1] != 'O' || data[2] != 'N') {
		return false;
	}

	uint8_t start_row = data[3];
	size_t payload_bytes = len - 4U;
	size_t rows = payload_bytes / NIGHT_MOON_ROW_BYTES;

	if (start_row >= NIGHT_MOON_H || rows == 0U) {
		return false;
	}
	if ((size_t)start_row + rows > NIGHT_MOON_H) {
		rows = NIGHT_MOON_H - start_row;
	}

	bool committed = false;

	MOON_LOCK();
	if (start_row == 0U) {
		moon_rx_expected_row = 0U;
	}
	/* Reject chunks if an earlier row was dropped so we never commit a torn frame */
	if ((uint16_t)start_row <= moon_rx_expected_row) {
		memcpy(&moon_rx_buf[(size_t)start_row * NIGHT_MOON_ROW_BYTES],
		       &data[4],
		       rows * NIGHT_MOON_ROW_BYTES);
		uint16_t end_row = (uint16_t)(start_row + rows);

		if (end_row > moon_rx_expected_row) {
			moon_rx_expected_row = end_row;
		}
		if (moon_rx_expected_row >= NIGHT_MOON_H) {
			memcpy(moon_active_buf, moon_rx_buf, NIGHT_MOON_BYTES);
			moon_valid = true;
			moon_yyyymmdd = current_yyyymmdd();
			moon_rx_expected_row = 0U;
			committed = true;
		}
	}
	MOON_UNLOCK();

#if defined(__ZEPHYR__)
	if (committed) {
		printk("[MOON] Synced 144x144 dithered moon image (%u B)\n",
		       (unsigned int)NIGHT_MOON_BYTES);
		(void)k_work_submit(&moon_save_work);
	}
#endif
	return committed;
}

bool night_moon_view_has_bitmap(void)
{
	MOON_LOCK();
	bool ok = moon_valid;

	MOON_UNLOCK();
	return ok;
}

void night_moon_view_load_demo(const uint8_t *bitmap, size_t len)
{
	if (bitmap == NULL || len < NIGHT_MOON_BYTES) {
		return;
	}
	MOON_LOCK();
	memcpy(moon_active_buf, bitmap, NIGHT_MOON_BYTES);
	moon_valid = true;
	moon_yyyymmdd = current_yyyymmdd();
	MOON_UNLOCK();
}

void night_moon_view_clear(void)
{
	MOON_LOCK();
	memset(moon_active_buf, 0, sizeof(moon_active_buf));
	moon_valid = false;
	moon_rx_expected_row = 0U;
	MOON_UNLOCK();
}

static void render_simple_crescent_fallback(void)
{
	/* Simple waxing crescent silhouette when no NASA moon image has been synced yet */
	const int cx = (int)(LPM_WIDTH / 2U);
	const int cy = (int)(MOON_ORIGIN_Y + (NIGHT_MOON_H / 2U));
	const int r_outer = 54;
	const int r_outer_sq = r_outer * r_outer;
	const int cut_cx = cx - 22;
	const int cut_cy = cy - 8;
	const int r_cut = 46;
	const int r_cut_sq = r_cut * r_cut;

	for (int dy = -r_outer; dy <= r_outer; dy++) {
		int y = cy + dy;

		if (y < 0 || y >= (int)LPM_HEIGHT) {
			continue;
		}
		for (int dx = -r_outer; dx <= r_outer; dx++) {
			if ((dx * dx + dy * dy) > r_outer_sq) {
				continue;
			}
			int x = cx + dx;

			if (x < 0 || x >= (int)LPM_WIDTH) {
				continue;
			}
			int cdx = x - cut_cx;
			int cdy = y - cut_cy;

			if ((cdx * cdx + cdy * cdy) > r_cut_sq) {
				lpm_fb_set_pixel((uint16_t)x, (uint16_t)y, LPM_WHITE);
			}
		}
	}
}

void night_moon_view_render(void)
{
	gfx_clear(LPM_BLACK);

	MOON_LOCK();
	if (moon_valid) {
		for (uint16_t y = 0U; y < NIGHT_MOON_H; y++) {
			const uint8_t *row = &moon_active_buf[(size_t)y * NIGHT_MOON_ROW_BYTES];
			uint16_t sy = (uint16_t)(MOON_ORIGIN_Y + y);

			for (uint16_t xb = 0U; xb < NIGHT_MOON_ROW_BYTES; xb++) {
				uint8_t byte = row[xb];

				if (byte == 0U) {
					continue;
				}
				uint16_t sx_base = (uint16_t)(MOON_ORIGIN_X + (xb * 8U));

				for (uint8_t bit = 0U; bit < 8U; bit++) {
					if ((byte & (uint8_t)(0x80U >> bit)) != 0U) {
						lpm_fb_set_pixel((uint16_t)(sx_base + bit),
								 sy, LPM_WHITE);
					}
				}
			}
		}
	} else {
		render_simple_crescent_fallback();
	}
	MOON_UNLOCK();

	struct watch_time_msg now;
	char time_str[8];

	time_mgr_get_now(&now);
	snprintf(time_str, sizeof(time_str), "%02u:%02u",
		 (unsigned int)now.hour, (unsigned int)now.min);
	ui_draw_text_centered(MOON_TIME_Y, time_str, LPM_WHITE, LPM_BLACK, 2U);
}
