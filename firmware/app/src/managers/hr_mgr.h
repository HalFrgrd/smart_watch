/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * BLE Central Heart Rate Monitor Manager (Polar H9 / Standard HRS 0x180D + BAS 0x180F)
 */

#ifndef SMARTWATCH_MANAGERS_HR_MGR_H_
#define SMARTWATCH_MANAGERS_HR_MGR_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "events/watch_events.h"

#define HR_SCAN_MAX_DEVICES 6U
#define HR_DEVICE_NAME_CAP  24U

struct hr_scan_device {
	char addr_str[18];
	uint8_t addr_type;
	uint8_t addr_val[6];
	char name[HR_DEVICE_NAME_CAP];
	int8_t rssi_dbm;
	bool is_saved;
	bool seen_in_scan;
};

int hr_mgr_init(void);

/* Active BLE scan for Heart Rate Service (0x180D) monitors (auto-enables BLE if OFF) */
int hr_mgr_start_scan(void);
void hr_mgr_stop_scan(void);
bool hr_mgr_is_scanning(void);

/* Connect to an entry from `hr_mgr_get_scan_list()`, reconnect last saved sensor, or disconnect */
int hr_mgr_connect_index(size_t idx);
int hr_mgr_connect_saved(void);
void hr_mgr_disconnect(void);

/* True while hr_mgr is actively retrying a dropped HR link in the background */
bool hr_mgr_is_reconnecting(void);

/* Called by ble_mgr immediately prior to bt_disable() */
void hr_mgr_on_ble_disabling(void);

/* Thread-safe snapshots for UI, status bar, and RTT */
void hr_mgr_get_snapshot(struct watch_hr_msg *out);
size_t hr_mgr_get_scan_list(struct hr_scan_device *out, size_t max_out);
void hr_mgr_get_connected_name(char *out, size_t cap);
bool hr_mgr_has_saved_sensor(char *name_out, size_t cap);

/*
 * Computes the BPM-synchronized heart flash state for the status bar.
 * Returns true during the active beat-ON pulse; writes ms until the next ON<->OFF
 * transition into `*next_toggle_ms_out` (0 if disconnected or no valid BPM).
 */
bool hr_mgr_get_heart_flash_phase(uint32_t *next_toggle_ms_out);

const char *hr_mgr_state_str(enum watch_hr_state state);

#endif /* SMARTWATCH_MANAGERS_HR_MGR_H_ */
