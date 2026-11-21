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

int ble_mgr_init(void);

void ble_mgr_set_mode(enum watch_ble_mode mode);
void ble_mgr_cycle_mode(void);
enum watch_ble_mode ble_mgr_get_mode(void);
enum watch_ble_state ble_mgr_get_state(void);
void ble_mgr_get_snapshot(struct watch_ble_msg *out);

void ble_mgr_set_power_state(enum watch_power_state pwr_state);
void ble_mgr_notify_battery_level(uint8_t soc_pct);

const char *ble_mgr_state_short_str(enum watch_ble_state state);
const char *ble_mgr_mode_str(enum watch_ble_mode mode);

#endif /* SMARTWATCH_MANAGERS_BLE_MGR_H_ */
