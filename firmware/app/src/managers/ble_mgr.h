/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Bluetooth LE 5.4 Status & Two-Gear Power Manager (`OFF` / `ON` / `ADV` / `CONNECTED`)
 */

#ifndef SMARTWATCH_MANAGERS_BLE_MGR_H_
#define SMARTWATCH_MANAGERS_BLE_MGR_H_

#include <stdbool.h>
#include <stdint.h>
#include "events/watch_events.h"

#define BLE_RSSI_HIST_CAP 64U

struct ble_link_debug_state {
	enum watch_ble_mode mode;
	enum watch_ble_state state;
	bool fast_gear;
	bool night_gear;
	int8_t tx_pwr_dbm;
	int8_t cur_rssi_dbm;       /* -127 when disconnected */
	int8_t min_rssi_dbm;
	int8_t max_rssi_dbm;
	uint16_t interval_1p25ms;  /* Units of 1.25 ms */
	uint16_t latency;
	uint16_t timeout_10ms;     /* Units of 10 ms */
	uint32_t conn_count;
	uint32_t conn_duration_s;
	char peer_addr[18];
	uint16_t sample_period_ms;
	uint16_t span_sec;
	uint16_t covered_sec;
	uint8_t hist_count;
	int8_t rssi_hist[BLE_RSSI_HIST_CAP];
};

int ble_mgr_init(void);

void ble_mgr_set_mode(enum watch_ble_mode mode);
void ble_mgr_cycle_mode(void);
enum watch_ble_mode ble_mgr_get_mode(void);
enum watch_ble_state ble_mgr_get_state(void);
void ble_mgr_get_snapshot(struct watch_ble_msg *out);
bool ble_mgr_is_controller_enabled(void);
int ble_mgr_ensure_enabled_for_central(void);

void ble_mgr_get_link_debug(uint16_t span_sec, struct ble_link_debug_state *out);
void ble_mgr_set_debug_fast_poll(bool enable);
void ble_mgr_poll_rssi_now(void);

void ble_mgr_set_power_state(enum watch_power_state pwr_state);
void ble_mgr_notify_battery_level(uint8_t soc_pct);
void ble_mgr_send_media_cmd(const char *action);
void ble_mgr_send_weather_cmd(const char *action);

const char *ble_mgr_state_short_str(enum watch_ble_state state);
const char *ble_mgr_mode_str(enum watch_ble_mode mode);

#endif /* SMARTWATCH_MANAGERS_BLE_MGR_H_ */
