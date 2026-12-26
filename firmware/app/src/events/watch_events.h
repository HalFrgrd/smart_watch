/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Typed Zephyr Bus (zbus) Channels & Event Payloads for SmartWatch rev13
 */

#ifndef SMARTWATCH_WATCH_EVENTS_H_
#define SMARTWATCH_WATCH_EVENTS_H_

#include <stdbool.h>
#include <stdint.h>
#include <zephyr/zbus/zbus.h>

/* =========================================================================
 * System Power States (SMF)
 * ========================================================================= */
enum watch_power_state {
	WATCH_POWER_WATCHFACE_IDLE = 0, /* Battery saver: 1/min clock, 1 Hz VCOM, idle sensors */
	WATCH_POWER_ACTIVE         = 1, /* Interactive battery session (auto-idle timeout)     */
	WATCH_POWER_USB_DOCKED     = 2, /* VBUS=1: unconstrained power, 4 Hz fuel gauge, fast  */
	WATCH_POWER_NIGHT_SLEEP    = 3, /* Quiet-hours battery sleep: moon, BMI off, slow BLE  */
};

/* =========================================================================
 * 1. Physical Input Channel (`chan_input`)
 * =========================================================================
 * Viewing watch face on B.Cu (LED1 = 12 o'clock, LED2 = 6 o'clock):
 *   - SW_1 (SW11, P0.04) = TOP-RIGHT
 *   - SW_2 (SW10, P1.07) = TOP-LEFT    (Hold ~600ms -> 5s Backlight; Settings -> Up)
 *   - SW_3 (SW9,  P0.00) = BOTTOM-LEFT (Settings -> Down; Cube -> Center yaw)
 *   - SW_4 (SW8,  P0.01) = BOTTOM-RIGHT(Global -> Cycle Screen)
 */
enum watch_button_id {
	WATCH_BTN_SW1_TOP_RIGHT    = 0,
	WATCH_BTN_SW2_TOP_LEFT     = 1,
	WATCH_BTN_SW3_BOTTOM_LEFT  = 2,
	WATCH_BTN_SW4_BOTTOM_RIGHT = 3,
	WATCH_BTN_COUNT            = 4,
};

enum watch_input_type {
	WATCH_INPUT_SHORT_PRESS = 0,
	WATCH_INPUT_LONG_PRESS  = 1,
	WATCH_INPUT_REPEAT      = 2,
};

struct watch_input_msg {
	enum watch_button_id button;
	enum watch_input_type type;
	uint8_t stuck_mask; /* Bit i = 1 if SW_(i+1) was shorted LOW at boot and still masked */
};

/* =========================================================================
 * 2. BLE Status Channel (`chan_ble`)
 * ========================================================================= */
enum watch_ble_mode {
	WATCH_BLE_MODE_ADV = 0, /* Radio ON + connectable advertising / auto-reconnect */
	WATCH_BLE_MODE_ON  = 1, /* Radio/Host ON, non-advertising (quiet standby)      */
	WATCH_BLE_MODE_OFF = 2, /* Radio completely OFF (sdc_disable, 0 uA RF)         */
	WATCH_BLE_MODE_COUNT = 3,
};

enum watch_ble_state {
	WATCH_BLE_STATE_OFF         = 0,
	WATCH_BLE_STATE_ON          = 1,
	WATCH_BLE_STATE_ADVERTISING = 2,
	WATCH_BLE_STATE_CONNECTED   = 3,
};

struct watch_ble_msg {
	enum watch_ble_mode mode;
	enum watch_ble_state state;
	bool fast_gear;
	bool night_gear;
};

/* =========================================================================
 * 3. Power & Fuel Gauge Channel (`chan_power`)
 * ========================================================================= */
enum watch_chg_state {
	WATCH_CHG_IDLE     = 0,
	WATCH_CHG_TRICKLE  = 1,
	WATCH_CHG_CC       = 2,
	WATCH_CHG_CV       = 3,
	WATCH_CHG_COMPLETE = 4,
};

struct watch_power_msg {
	bool vbus_present;
	enum watch_chg_state chg_state;
	float vbat_v;
	float ibat_ma; /* Positive = charging into battery, Negative = discharging */
	float soc_pct; /* 0.0 .. 100.0 % */
	float soh_pct; /* Learned State-of-Health % */
	int32_t tte_min; /* >= 0 when valid discharging, -1 when N/A */
	int32_t ttf_min; /* >= 0 when valid charging,    -1 when N/A */
};

/* =========================================================================
 * 4. Wall-Clock Calendar Channel (`chan_time`)
 * ========================================================================= */
struct watch_time_msg {
	uint16_t year; /* e.g. 2026 */
	uint8_t month; /* 1..12 */
	uint8_t mday;  /* 1..31 */
	uint8_t wday;  /* 0=SUN .. 6=SAT */
	uint8_t hour;  /* 0..23 */
	uint8_t min;   /* 0..59 */
	uint8_t sec;   /* 0..59 */
	bool minute_boundary;
};

/* =========================================================================
 * 5. Slow Environmental & Activity Sensor Channel (`chan_sensor`)
 * ========================================================================= */
struct watch_sensor_msg {
	float temp_c;
	float rh_pct;
	uint32_t steps;
	bool env_valid;
};

/* =========================================================================
 * 6. BLE Central Heart Rate Sensor Channel (`chan_hr`)
 * ========================================================================= */
enum watch_hr_state {
	WATCH_HR_STATE_DISCONNECTED = 0,
	WATCH_HR_STATE_SCANNING     = 1,
	WATCH_HR_STATE_CONNECTING   = 2,
	WATCH_HR_STATE_CONNECTED    = 3,
};

#define WATCH_HR_BATT_UNKNOWN 0xFFU

struct watch_hr_msg {
	enum watch_hr_state state;
	uint16_t bpm;             /* 0 when disconnected or no valid reading */
	uint8_t batt_pct;         /* 0..100, or WATCH_HR_BATT_UNKNOWN (0xFF) */
	bool contact_supported;
	bool contact_detected;
	int8_t rssi_dbm;          /* -127 when unavailable */
	uint8_t scan_count;       /* Number of HRS peripherals in scan list */
};

/* Union sized for `zbus_sub_wait_msg()` static receive buffer */
union watch_zbus_msg_buf {
	struct watch_input_msg input;
	struct watch_ble_msg ble;
	struct watch_power_msg power;
	struct watch_time_msg time;
	struct watch_sensor_msg sensor;
	struct watch_hr_msg hr;
};

ZBUS_CHAN_DECLARE(chan_input, chan_ble, chan_power, chan_time, chan_sensor, chan_hr);
ZBUS_OBS_DECLARE(ui_evt_sub);

#endif /* SMARTWATCH_WATCH_EVENTS_H_ */
