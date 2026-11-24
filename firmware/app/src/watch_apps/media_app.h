/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Phone Media Controller & 8-Color Dithered Album Cover Art Screen
 */

#ifndef SMARTWATCH_WATCH_APPS_MEDIA_APP_H_
#define SMARTWATCH_WATCH_APPS_MEDIA_APP_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MEDIA_ART_W          72U
#define MEDIA_ART_H          72U
#define MEDIA_ART_ROW_BYTES  36U /* 2 pixels per byte (low nibble = even x, high nibble = odd x) */

/* Parse "MEDIA:<play 0|1>:<vol 0..100>:<pos_s>:<dur_s>:<app>|<title>|<artist>" */
void media_app_handle_wire_meta(const char *payload);

/* Ingest binary album art chunk: [0..2]="ART", [3]=start_row, [4..]=packed 36B rows */
void media_app_handle_art_chunk(const uint8_t *data, size_t len);

/* Clear all media metadata and album art when disconnected or when no session is active */
void media_app_clear(void);
void media_app_clear_art(void);

/* Load procedural dithered sample album art (used in desktop simulator) */
void media_app_load_demo_state(void);

/* Returns true when the current track title is wider than the screen and needs 24 FPS marquee scrolling */
bool media_app_needs_anim(void);

#endif /* SMARTWATCH_WATCH_APPS_MEDIA_APP_H_ */
