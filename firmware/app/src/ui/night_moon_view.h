/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Night Deep Sleep Moon Phase Screen (`144x144` 1-bpp dithered bitmap + small HH:MM)
 */

#ifndef SMARTWATCH_UI_NIGHT_MOON_VIEW_H_
#define SMARTWATCH_UI_NIGHT_MOON_VIEW_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define NIGHT_MOON_W          144U
#define NIGHT_MOON_H          144U
#define NIGHT_MOON_ROW_BYTES   18U /* 144 / 8 px/byte, MSB-first (bit 7 = leftmost pixel) */
#define NIGHT_MOON_BYTES     (NIGHT_MOON_H * NIGHT_MOON_ROW_BYTES) /* 2592 bytes */

/* Loads cached dithered moon bitmap from `/lfs/moon.bin` once LittleFS is mounted */
void night_moon_view_on_flash_log_ready(void);

/*
 * Handles a binary moon bitmap chunk written over Hasio Command characteristic (4F03):
 *   [0..2]="MON", [3]=start_row (0..143), [4..]=N * 18-byte packed 1-bpp rows.
 * Returns true when a complete frame has been committed.
 */
bool night_moon_view_handle_chunk(const uint8_t *data, size_t len);

/* Renders the full 176x176 Night Sleep Moon screen into the MIP framebuffer */
void night_moon_view_render(void);

/* Returns true if a phone-synced NASA dithered moon bitmap is currently loaded */
bool night_moon_view_has_bitmap(void);

/* Helper for simulator testing: load or clear an in-memory 1-bpp moon bitmap */
void night_moon_view_load_demo(const uint8_t *bitmap, size_t len);
void night_moon_view_clear(void);

#endif /* SMARTWATCH_UI_NIGHT_MOON_VIEW_H_ */
