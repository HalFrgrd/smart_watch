/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Two-Mode Weather Forecast & Dark Inky-Frame Rain Radar Screen
 *   Mode 0: Forecast Stats (Temp, Feels Like, Rain %, Hi/Lo, Wind, PirateWeather summary)
 *   Mode 1: Full-Bleed 176x176 Dark 8-Color Rain Radar (Now + 30m forecast)
 */

#ifndef SMARTWATCH_WATCH_APPS_WEATHER_APP_H_
#define SMARTWATCH_WATCH_APPS_WEATHER_APP_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define WEATHER_RADAR_W          176U
#define WEATHER_RADAR_H          176U
#define WEATHER_RADAR_ROW_BYTES   88U /* 2 px/byte (low nibble = even x, high nibble = odd x) */

/*
 * Parse wire metadata:
 *   "<temp_x10>:<feels_x10>:<hi24_x10>:<lo24_x10>:<rain24_pct>:<wind24_kmh>:<fetch_unix_s>:"
 *   "<icon>|<place>|<summary_24h>[|<summary_60m>[|<hi60_x10>:<lo60_x10>:<rain60_pct>:<wind60_kmh>]]"
 */
void weather_app_handle_wire_meta(const char *payload);

/*
 * Ingest binary radar chunk:
 *   [0..2]="RAD", [3]=start_row (0..175), [4..]=N * 88-byte packed rows.
 * Returns true when the final row arrives (caller may trigger screen redraw).
 */
bool weather_app_handle_radar_chunk(const uint8_t *data, size_t len);

/* Load sample packed 4bpp radar bitmap directly (used by desktop simulator) */
void weather_app_load_demo_radar(const uint8_t *packed_4bpp, size_t len, uint32_t fetch_unix_s);

/* Returns true while a weather/radar BLE refresh spinner is actively animating */
bool weather_app_needs_anim(void);

void weather_app_clear(void);

#endif /* SMARTWATCH_WATCH_APPS_WEATHER_APP_H_ */
