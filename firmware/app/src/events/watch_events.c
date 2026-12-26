/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Zephyr Bus (zbus) Channel Definitions for SmartWatch rev13
 */

#include "events/watch_events.h"
#include <zephyr/sys/util.h>

/* Ensure static net_buf pool size in prj.conf always fits our largest message */
BUILD_ASSERT(sizeof(union watch_zbus_msg_buf) <=
	     CONFIG_ZBUS_MSG_SUBSCRIBER_NET_BUF_STATIC_DATA_SIZE,
	     "Increase CONFIG_ZBUS_MSG_SUBSCRIBER_NET_BUF_STATIC_DATA_SIZE");

ZBUS_CHAN_DEFINE(chan_input,
		 struct watch_input_msg,
		 NULL,
		 NULL,
		 ZBUS_OBSERVERS(ui_evt_sub),
		 ZBUS_MSG_INIT(.button = WATCH_BTN_SW1_TOP_RIGHT,
			       .type = WATCH_INPUT_SHORT_PRESS,
			       .stuck_mask = 0U));

ZBUS_CHAN_DEFINE(chan_ble,
		 struct watch_ble_msg,
		 NULL,
		 NULL,
		 ZBUS_OBSERVERS(ui_evt_sub),
		 ZBUS_MSG_INIT(.mode = WATCH_BLE_MODE_ADV,
			       .state = WATCH_BLE_STATE_OFF,
			       .fast_gear = false,
			       .night_gear = false));

ZBUS_CHAN_DEFINE(chan_power,
		 struct watch_power_msg,
		 NULL,
		 NULL,
		 ZBUS_OBSERVERS(ui_evt_sub),
		 ZBUS_MSG_INIT(.vbus_present = false,
			       .chg_state = WATCH_CHG_IDLE,
			       .vbat_v = 3.80f,
			       .ibat_ma = 0.0f,
			       .soc_pct = 50.0f,
			       .soh_pct = 100.0f,
			       .tte_min = -1,
			       .ttf_min = -1));

ZBUS_CHAN_DEFINE(chan_time,
		 struct watch_time_msg,
		 NULL,
		 NULL,
		 ZBUS_OBSERVERS(ui_evt_sub),
		 ZBUS_MSG_INIT(.year = 2026U,
			       .month = 11U,
			       .mday = 21U,
			       .wday = 6U,
			       .hour = 12U,
			       .min = 0U,
			       .sec = 0U,
			       .minute_boundary = true));

ZBUS_CHAN_DEFINE(chan_sensor,
		 struct watch_sensor_msg,
		 NULL,
		 NULL,
		 ZBUS_OBSERVERS(ui_evt_sub),
		 ZBUS_MSG_INIT(.temp_c = 25.0f,
			       .rh_pct = 45.0f,
			       .steps = 0U,
			       .env_valid = false));

ZBUS_CHAN_DEFINE(chan_hr,
		 struct watch_hr_msg,
		 NULL,
		 NULL,
		 ZBUS_OBSERVERS(ui_evt_sub),
		 ZBUS_MSG_INIT(.state = WATCH_HR_STATE_DISCONNECTED,
			       .bpm = 0U,
			       .batt_pct = WATCH_HR_BATT_UNKNOWN,
			       .contact_supported = false,
			       .contact_detected = false,
			       .rssi_dbm = -127,
			       .scan_count = 0U));
