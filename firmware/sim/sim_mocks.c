/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Host Simulator Mock Managers (`ble_mgr`, `power_mgr`, `time_mgr`, `feedback_mgr`,
 * `sensor_mgr`) + Auto-Sorted Watch App Registry + Monotonic Kernel Time Shim.
 */

#define _POSIX_C_SOURCE 200809L

#include "sim_internal.h"
#include "build_info.h"
#include "hal/lpm013m126a.h"
#include "managers/ble_mgr.h"
#include "managers/feedback_mgr.h"
#include "managers/watch_tunes.h"
#include "managers/flash_log.h"
#include "managers/hr_mgr.h"
#include "managers/power_mgr.h"
#include "managers/sensor_mgr.h"
#include "managers/sports_mgr.h"
#include "managers/time_mgr.h"
#include "watch_apps/media_app.h"
#include "watch_apps/weather_app.h"
#include "sim_weather_sample.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

/* =========================================================================
 * 1. Zephyr Kernel Monotonic Time Shim
 * ========================================================================= */
static struct timespec boot_ts;
static bool boot_ts_init;

static void ensure_boot_ts(void)
{
	if (!boot_ts_init) {
		clock_gettime(CLOCK_MONOTONIC, &boot_ts);
		boot_ts_init = true;
	}
}

int64_t k_uptime_get(void)
{
	struct timespec now;

	ensure_boot_ts();
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (int64_t)(now.tv_sec - boot_ts.tv_sec) * 1000LL +
	       (int64_t)(now.tv_nsec - boot_ts.tv_nsec) / 1000000LL;
}

uint32_t k_cycle_get_32(void)
{
	struct timespec now;

	ensure_boot_ts();
	clock_gettime(CLOCK_MONOTONIC, &now);
	uint64_t us = (uint64_t)(now.tv_sec - boot_ts.tv_sec) * 1000000ULL +
		      (uint64_t)(now.tv_nsec - boot_ts.tv_nsec) / 1000ULL;

	return (uint32_t)us; /* 1 tick = 1 us in host simulator */
}

uint32_t k_cyc_to_us_floor32(uint32_t cyc)
{
	return cyc;
}

/* =========================================================================
 * 2. Auto-Sorted Iterable Watch App Registry
 * ========================================================================= */
#define SIM_MAX_APPS 16U

struct sim_app_entry {
	const char *sym_name;
	const struct watch_app_api *app;
};

static struct sim_app_entry reg_apps[SIM_MAX_APPS];
static size_t reg_app_count;

void sim_register_watch_app(const char *sym_name, const struct watch_app_api *app)
{
	if (reg_app_count >= SIM_MAX_APPS || app == NULL) {
		return;
	}
	/* Insertion sort by symbol name (matches Zephyr SORT_BY_NAME linker order!) */
	size_t pos = reg_app_count;

	while (pos > 0U && strcmp(sym_name, reg_apps[pos - 1U].sym_name) < 0) {
		reg_apps[pos] = reg_apps[pos - 1U];
		pos--;
	}
	reg_apps[pos].sym_name = sym_name;
	reg_apps[pos].app = app;
	reg_app_count++;
}

size_t sim_get_app_count(void)
{
	return reg_app_count;
}

const struct watch_app_api *sim_get_app_at(size_t idx)
{
	if (idx >= reg_app_count) {
		return NULL;
	}
	return reg_apps[idx].app;
}

/* =========================================================================
 * 3. Mock BLE Manager
 * ========================================================================= */
static struct watch_ble_msg sim_ble = {
	.mode = WATCH_BLE_MODE_ADV,
	.state = WATCH_BLE_STATE_ADVERTISING,
	.fast_gear = false,
	.night_gear = false,
};

static void emit_ble(void)
{
	union watch_zbus_msg_buf buf;

	buf.ble = sim_ble;
	sim_notify_event(WATCH_EVT_BLE, &buf);
}

int ble_mgr_init(void)
{
	return 0;
}

void ble_mgr_set_mode(enum watch_ble_mode mode)
{
	sim_ble.mode = mode;
	if (mode == WATCH_BLE_MODE_OFF) {
		hr_mgr_on_ble_disabling();
		sim_ble.state = WATCH_BLE_STATE_OFF;
	} else if (mode == WATCH_BLE_MODE_ON) {
		sim_ble.state = WATCH_BLE_STATE_ON;
	} else {
		sim_ble.state = WATCH_BLE_STATE_ADVERTISING;
	}
	emit_ble();
}

void ble_mgr_cycle_mode(void)
{
	enum watch_ble_mode next = (enum watch_ble_mode)(
		((unsigned int)sim_ble.mode + 1U) % (unsigned int)WATCH_BLE_MODE_COUNT);

	ble_mgr_set_mode(next);
}

enum watch_ble_mode ble_mgr_get_mode(void)
{
	return sim_ble.mode;
}

enum watch_ble_state ble_mgr_get_state(void)
{
	return sim_ble.state;
}

void ble_mgr_get_snapshot(struct watch_ble_msg *out)
{
	if (out != NULL) {
		*out = sim_ble;
	}
}

bool ble_mgr_is_controller_enabled(void)
{
	return sim_ble.mode != WATCH_BLE_MODE_OFF;
}

int ble_mgr_ensure_enabled_for_central(void)
{
	if (sim_ble.mode == WATCH_BLE_MODE_OFF) {
		ble_mgr_set_mode(WATCH_BLE_MODE_ON);
	}
	return 0;
}

#define SIM_BLE_CHART_PTS 61U /* 60 intervals matching ble_mgr.c */

static bool sim_ble_fast_poll;
static int64_t sim_last_ble_poll_ms;
static int8_t sim_rssi_hist[SIM_BLE_CHART_PTS];
static uint8_t sim_rssi_hist_count;
static uint32_t sim_rssi_step;

static void sim_ble_seed_rssi_once(void)
{
	if (sim_rssi_hist_count > 0U) {
		return;
	}
	for (uint8_t i = 0U; i < SIM_BLE_CHART_PTS; i++) {
		float ph = (float)i * 0.22f;
		int r = (int)lroundf(-58.0f + 7.5f * sinf(ph) + 3.0f * cosf(ph * 2.3f));

		sim_rssi_hist[i] = (int8_t)r;
	}
	sim_rssi_hist_count = SIM_BLE_CHART_PTS;
	sim_rssi_step = SIM_BLE_CHART_PTS;
}

static void sim_ble_push_next_rssi(void)
{
	sim_ble_seed_rssi_once();
	float ph = (float)sim_rssi_step * 0.22f;
	int r = (int)lroundf(-58.0f + 7.5f * sinf(ph) + 3.0f * cosf(ph * 2.3f));

	if (r > -30) {
		r = -30;
	}
	if (r < -98) {
		r = -98;
	}
	memmove(&sim_rssi_hist[0], &sim_rssi_hist[1], SIM_BLE_CHART_PTS - 1U);
	sim_rssi_hist[SIM_BLE_CHART_PTS - 1U] = (int8_t)r;
	sim_rssi_step++;
}

void ble_mgr_get_link_debug(uint16_t span_sec, struct ble_link_debug_state *out)
{
	if (out == NULL) {
		return;
	}
	sim_ble_seed_rssi_once();
	memset(out, 0, sizeof(*out));
	if (span_sec == 0U) {
		span_sec = 30U;
	}
	out->span_sec = span_sec;
	/* Simulate 20 minutes (1200 s) of recorded BLE session so 30S/2M/10M fill 100% and 1H shows right-anchored trace */
	const uint16_t sim_avail_sec = 1200U;
	uint16_t cov = (sim_avail_sec < span_sec) ? sim_avail_sec : span_sec;

	out->covered_sec = cov;
	out->mode = sim_ble.mode;
	out->state = sim_ble.state;
	out->fast_gear = sim_ble.fast_gear;
	out->night_gear = sim_ble.night_gear;
	out->tx_pwr_dbm = 8;
	out->interval_1p25ms = sim_ble.fast_gear ? 12U : 36U;
	out->latency = sim_ble.fast_gear ? 0U : 4U;
	out->timeout_10ms = 400U;
	out->conn_count = 3U;
	out->conn_duration_s = sim_avail_sec + (uint32_t)(k_uptime_get() / 1000LL);
	snprintf(out->peer_addr, sizeof(out->peer_addr), "E4:5F:01:9A:2C:11");
	out->sample_period_ms = 500U;
	out->hist_count = sim_rssi_hist_count;

	int8_t lo = 127;
	int8_t hi = -127;

	for (uint8_t i = 0U; i < sim_rssi_hist_count; i++) {
		int8_t v = sim_rssi_hist[i];

		out->rssi_hist[i] = v;
		if (v < lo) {
			lo = v;
		}
		if (v > hi) {
			hi = v;
		}
	}
	out->min_rssi_dbm = lo;
	out->max_rssi_dbm = hi;
	out->cur_rssi_dbm = (sim_ble.state == WATCH_BLE_STATE_CONNECTED)
		? out->rssi_hist[sim_rssi_hist_count - 1U]
		: -127;
}

void ble_mgr_set_debug_fast_poll(bool enable)
{
	sim_ble_fast_poll = enable;
	sim_last_ble_poll_ms = k_uptime_get();
}

void ble_mgr_poll_rssi_now(void)
{
	sim_ble_push_next_rssi();
	emit_ble();
}

void ble_mgr_set_power_state(enum watch_power_state pwr_state)
{
	sim_ble.fast_gear = (pwr_state == WATCH_POWER_USB_DOCKED);
	sim_ble.night_gear = (pwr_state == WATCH_POWER_NIGHT_SLEEP);
}

void ble_mgr_notify_battery_level(uint8_t soc_pct)
{
	(void)soc_pct;
}

void ble_mgr_send_media_cmd(const char *action)
{
	printf("[SIM][BLE] Media command -> Phone: %s\n", (action != NULL) ? action : "");
}

static bool sim_radar_tx_active;
static uint16_t sim_radar_tx_row;
static int64_t sim_last_radar_chunk_ms;

void ble_mgr_send_weather_cmd(const char *action)
{
	printf("[SIM][BLE] Weather command -> Phone: %s\n", (action != NULL) ? action : "");
	if (action != NULL && strcmp(action, "SYNC") == 0) {
		sim_radar_tx_active = true;
		sim_radar_tx_row = 0U;
		sim_last_radar_chunk_ms = k_uptime_get();
	}
}

void sim_mocks_preview_radar_sync(uint16_t loaded_rows)
{
	for (uint16_t r = 0U; r + 2U <= loaded_rows && r + 2U <= WEATHER_RADAR_H;
	     r = (uint16_t)(r + 2U)) {
		uint8_t pkt[4U + 2U * WEATHER_RADAR_ROW_BYTES];

		pkt[0] = 'R';
		pkt[1] = 'A';
		pkt[2] = 'D';
		pkt[3] = (uint8_t)r;
		memcpy(&pkt[4],
		       &sim_weather_radar_4bpp[r * WEATHER_RADAR_ROW_BYTES],
		       2U * WEATHER_RADAR_ROW_BYTES);
		(void)weather_app_handle_radar_chunk(pkt, sizeof(pkt));
	}
	sim_radar_tx_row = loaded_rows;
}

void sim_mocks_finish_radar_sync(void)
{
	sim_radar_tx_active = false;
	sim_radar_tx_row = 0U;
	weather_app_load_demo_radar(
		sim_weather_radar_4bpp, sizeof(sim_weather_radar_4bpp), 1795467435U);
}

const char *ble_mgr_state_short_str(enum watch_ble_state state)
{
	switch (state) {
	case WATCH_BLE_STATE_CONNECTED:   return "CON";
	case WATCH_BLE_STATE_ADVERTISING: return "ADV";
	case WATCH_BLE_STATE_ON:          return "ON";
	case WATCH_BLE_STATE_OFF:
	default:                          return "OFF";
	}
}

const char *ble_mgr_mode_str(enum watch_ble_mode mode)
{
	switch (mode) {
	case WATCH_BLE_MODE_ADV: return "ADV";
	case WATCH_BLE_MODE_ON:  return "ON";
	case WATCH_BLE_MODE_OFF:
	default:                 return "OFF";
	}
}

void sim_mocks_toggle_ble_connected(void)
{
	if (sim_ble.mode != WATCH_BLE_MODE_ADV) {
		sim_ble.mode = WATCH_BLE_MODE_ADV;
		sim_ble.state = WATCH_BLE_STATE_CONNECTED;
	} else if (sim_ble.state == WATCH_BLE_STATE_CONNECTED) {
		sim_ble.state = WATCH_BLE_STATE_ADVERTISING;
	} else {
		sim_ble.state = WATCH_BLE_STATE_CONNECTED;
	}
	emit_ble();
}

/* =========================================================================
 * 3b. Mock BLE Central HR Sensor Manager (Polar H9)
 * ========================================================================= */
static struct watch_hr_msg sim_hr = {
	.state = WATCH_HR_STATE_DISCONNECTED,
	.bpm = 0U,
	.batt_pct = WATCH_HR_BATT_UNKNOWN,
	.contact_supported = true,
	.contact_detected = false,
	.rssi_dbm = -127,
	.scan_count = 0U,
};

static struct hr_scan_device sim_hr_scan[HR_SCAN_MAX_DEVICES];
static size_t sim_hr_scan_count;
static char sim_hr_conn_name[HR_DEVICE_NAME_CAP] = "Polar H9 4A7B1C2D";
static bool sim_hr_has_saved = true;
static bool sim_hr_reconnecting;
static int64_t sim_hr_scan_start_ms;
static int64_t sim_hr_conn_start_ms;
static int64_t sim_hr_last_sample_ms;
static int64_t sim_hr_beat_epoch_ms;
static uint16_t sim_hr_beat_period_ms;
static int sim_hr_manual_bpm; /* 0 = automatic (72 rest / 148 active) */
static bool sim_hr_force_solid_beat;

static void emit_hr(void)
{
	union watch_zbus_msg_buf buf;

	buf.hr = sim_hr;
	sim_notify_event(WATCH_EVT_HR, &buf);
}

static void sim_hr_update_beat_period(uint16_t bpm, int64_t now_ms)
{
	if (bpm < 30U || bpm > 240U) {
		sim_hr_beat_period_ms = 0U;
		return;
	}
	uint16_t new_period = (uint16_t)(60000U / bpm);

	if (sim_hr_beat_period_ms == 0U) {
		sim_hr_beat_epoch_ms = now_ms;
		sim_hr_beat_period_ms = new_period;
	} else if (new_period != sim_hr_beat_period_ms) {
		int64_t el = now_ms - sim_hr_beat_epoch_ms;

		if (el < 0LL) {
			el = 0LL;
		}
		uint32_t old_ph = (uint32_t)(el % (int64_t)sim_hr_beat_period_ms);
		uint32_t new_ph = (uint32_t)(((uint64_t)old_ph * new_period) /
					     sim_hr_beat_period_ms);

		sim_hr_beat_epoch_ms = now_ms - (int64_t)new_ph;
		sim_hr_beat_period_ms = new_period;
	}
}

int hr_mgr_init(void)
{
	return 0;
}

int hr_mgr_start_scan(void)
{
	(void)ble_mgr_ensure_enabled_for_central();
	memset(sim_hr_scan, 0, sizeof(sim_hr_scan));
	sim_hr_scan_count = 0U;
	if (sim_hr_has_saved) {
		snprintf(sim_hr_scan[0].name, sizeof(sim_hr_scan[0].name), "%s", sim_hr_conn_name);
		snprintf(sim_hr_scan[0].addr_str, sizeof(sim_hr_scan[0].addr_str),
			 "A0:9E:1A:4A:7B:1C");
		sim_hr_scan[0].rssi_dbm = -127;
		sim_hr_scan[0].is_saved = true;
		sim_hr_scan[0].seen_in_scan = false;
		sim_hr_scan_count = 1U;
	}
	sim_hr.state = WATCH_HR_STATE_SCANNING;
	sim_hr.scan_count = (uint8_t)sim_hr_scan_count;
	sim_hr_scan_start_ms = k_uptime_get();
	emit_hr();
	return 0;
}

void hr_mgr_stop_scan(void)
{
	if (sim_hr.state == WATCH_HR_STATE_SCANNING) {
		sim_hr.state = WATCH_HR_STATE_DISCONNECTED;
		emit_hr();
	}
}

bool hr_mgr_is_scanning(void)
{
	return sim_hr.state == WATCH_HR_STATE_SCANNING;
}

int hr_mgr_connect_index(size_t idx)
{
	if (idx >= sim_hr_scan_count) {
		return -1;
	}
	(void)ble_mgr_ensure_enabled_for_central();
	snprintf(sim_hr_conn_name, sizeof(sim_hr_conn_name), "%s", sim_hr_scan[idx].name);
	sim_hr_reconnecting = false;
	sim_hr.state = WATCH_HR_STATE_CONNECTING;
	sim_hr.rssi_dbm = sim_hr_scan[idx].rssi_dbm;
	sim_hr_conn_start_ms = k_uptime_get();
	emit_hr();
	return 0;
}

int hr_mgr_connect_saved(void)
{
	if (sim_hr.state == WATCH_HR_STATE_CONNECTED ||
	    sim_hr.state == WATCH_HR_STATE_CONNECTING) {
		return 0;
	}
	if (!sim_hr_has_saved) {
		return -1;
	}
	(void)ble_mgr_ensure_enabled_for_central();
	sim_hr_reconnecting = false;
	sim_hr.state = WATCH_HR_STATE_CONNECTING;
	sim_hr.rssi_dbm = -62;
	sim_hr_conn_start_ms = k_uptime_get();
	emit_hr();
	return 0;
}

bool hr_mgr_is_reconnecting(void)
{
	return sim_hr_reconnecting && (sim_hr.state == WATCH_HR_STATE_DISCONNECTED);
}

void hr_mgr_disconnect(void)
{
	sim_hr_reconnecting = false;
	sim_hr.state = WATCH_HR_STATE_DISCONNECTED;
	sim_hr.bpm = 0U;
	sim_hr.batt_pct = WATCH_HR_BATT_UNKNOWN;
	sim_hr.contact_detected = false;
	sim_hr.rssi_dbm = -127;
	sim_hr_beat_period_ms = 0U;
	sim_hr_force_solid_beat = false;
	emit_hr();
}

void hr_mgr_on_ble_disabling(void)
{
	hr_mgr_disconnect();
}

void hr_mgr_get_snapshot(struct watch_hr_msg *out)
{
	if (out != NULL) {
		*out = sim_hr;
	}
}

size_t hr_mgr_get_scan_list(struct hr_scan_device *out, size_t max_out)
{
	if (out == NULL || max_out == 0U) {
		return 0U;
	}
	size_t n = (sim_hr_scan_count < max_out) ? sim_hr_scan_count : max_out;

	if (n > 0U) {
		memcpy(out, sim_hr_scan, n * sizeof(out[0]));
	}
	return n;
}

void hr_mgr_get_connected_name(char *out, size_t cap)
{
	if (out != NULL && cap > 0U) {
		snprintf(out, cap, "%s", sim_hr_conn_name);
	}
}

bool hr_mgr_has_saved_sensor(char *name_out, size_t cap)
{
	if (sim_hr_has_saved && name_out != NULL && cap > 0U) {
		snprintf(name_out, cap, "%s", sim_hr_conn_name);
	}
	return sim_hr_has_saved;
}

bool hr_mgr_get_heart_flash_phase(uint32_t *next_toggle_ms_out)
{
	if (sim_hr.state != WATCH_HR_STATE_CONNECTED || sim_hr.bpm < 30U || sim_hr.bpm > 240U) {
		if (next_toggle_ms_out != NULL) {
			*next_toggle_ms_out = 0U;
		}
		return false;
	}
	if (sim_hr_force_solid_beat) {
		if (next_toggle_ms_out != NULL) {
			*next_toggle_ms_out = 0U;
		}
		return true;
	}
	int64_t now_ms = k_uptime_get();

	if (sim_hr_beat_period_ms == 0U) {
		sim_hr_update_beat_period(sim_hr.bpm, now_ms);
	}
	uint32_t period = sim_hr_beat_period_ms;
	uint32_t on_ms = CLAMP((period * 35U) / 100U, 110U, 240U);
	int64_t el = now_ms - sim_hr_beat_epoch_ms;

	if (el < 0LL) {
		el = 0LL;
	}
	uint32_t ph = (uint32_t)(el % (int64_t)period);

	if (ph < on_ms) {
		if (next_toggle_ms_out != NULL) {
			*next_toggle_ms_out = on_ms - ph;
		}
		return true;
	}
	if (next_toggle_ms_out != NULL) {
		*next_toggle_ms_out = period - ph;
	}
	return false;
}

const char *hr_mgr_state_str(enum watch_hr_state state)
{
	switch (state) {
	case WATCH_HR_STATE_SCANNING:     return "SCAN";
	case WATCH_HR_STATE_CONNECTING:   return "CONN...";
	case WATCH_HR_STATE_CONNECTED:    return "CON";
	case WATCH_HR_STATE_DISCONNECTED:
	default:                          return "OFF";
	}
}

void sim_mocks_hr_populate_scan_now(void)
{
	memset(sim_hr_scan, 0, sizeof(sim_hr_scan));
	snprintf(sim_hr_scan[0].name, sizeof(sim_hr_scan[0].name), "Polar H9 4A7B1C2D");
	snprintf(sim_hr_scan[0].addr_str, sizeof(sim_hr_scan[0].addr_str), "A0:9E:1A:4A:7B:1C");
	sim_hr_scan[0].rssi_dbm = -56;
	sim_hr_scan[0].is_saved = sim_hr_has_saved;
	sim_hr_scan[0].seen_in_scan = true;

	snprintf(sim_hr_scan[1].name, sizeof(sim_hr_scan[1].name), "Polar H10 8F31A209");
	snprintf(sim_hr_scan[1].addr_str, sizeof(sim_hr_scan[1].addr_str), "A0:9E:1A:8F:31:A2");
	sim_hr_scan[1].rssi_dbm = -74;
	sim_hr_scan[1].is_saved = false;
	sim_hr_scan[1].seen_in_scan = true;

	sim_hr_scan_count = 2U;
	sim_hr.scan_count = 2U;
	emit_hr();
}

void sim_mocks_hr_force_connect_demo(uint16_t bpm, uint8_t batt_pct)
{
	snprintf(sim_hr_conn_name, sizeof(sim_hr_conn_name), "Polar H9 4A7B1C2D");
	sim_hr_has_saved = true;
	sim_hr.state = WATCH_HR_STATE_CONNECTED;
	sim_hr.bpm = bpm;
	sim_hr.batt_pct = batt_pct;
	sim_hr.contact_supported = true;
	sim_hr.contact_detected = true;
	sim_hr.rssi_dbm = -58;
	sim_hr_last_sample_ms = k_uptime_get();
	sim_hr_update_beat_period(bpm, sim_hr_last_sample_ms);
	sim_hr_force_solid_beat = true;
	emit_hr();
}

void sim_mocks_hr_force_disconnect(void)
{
	hr_mgr_disconnect();
}

void sim_mocks_hr_clear_saved(void)
{
	sim_hr_has_saved = false;
	sim_hr_scan_count = 0U;
	sim_hr.scan_count = 0U;
}

void sim_mocks_toggle_hr_connected(void)
{
	if (sim_hr.state == WATCH_HR_STATE_CONNECTED) {
		hr_mgr_disconnect();
		printf("[SIM][HR] Polar H9 disconnected\n");
	} else {
		uint16_t bpm = (sim_hr_manual_bpm > 0)
			? (uint16_t)sim_hr_manual_bpm
			: (sports_mgr_is_active() ? 148U : 72U);

		sim_mocks_hr_force_connect_demo(bpm, 87U);
		sim_hr_force_solid_beat = false;
		printf("[SIM][HR] Polar H9 connected (%u BPM, 87%% batt)\n", (unsigned int)bpm);
	}
}

void sim_mocks_adjust_hr_bpm(int delta_bpm)
{
	int cur = (sim_hr_manual_bpm > 0) ? sim_hr_manual_bpm :
		  (sim_hr.bpm > 0U ? (int)sim_hr.bpm : 140);

	cur = CLAMP(cur + delta_bpm, 40, 210);
	sim_hr_manual_bpm = cur;
	if (sim_hr.state == WATCH_HR_STATE_CONNECTED) {
		sim_hr.bpm = (uint16_t)cur;
		sim_hr_update_beat_period(sim_hr.bpm, k_uptime_get());
		emit_hr();
	}
	printf("[SIM][HR] Target BPM -> %d\n", cur);
}

/* =========================================================================
 * 4. Mock Power & Fuel Gauge Manager
 * ========================================================================= */
static struct watch_power_msg sim_pwr = {
	.vbus_present = false,
	.chg_state = WATCH_CHG_IDLE,
	.vbat_v = 3.96f,
	.ibat_ma = -1.2f,
	.soc_pct = 84.0f,
	.soh_pct = 100.0f,
	.tte_min = 4200,
	.ttf_min = -1,
};

static void emit_power(void)
{
	union watch_zbus_msg_buf buf;

	buf.power = sim_pwr;
	sim_notify_event(WATCH_EVT_POWER, &buf);
}

int power_mgr_init(void)
{
	return 0;
}

void power_mgr_set_power_state(enum watch_power_state state)
{
	(void)state;
}

void power_mgr_notify_usb_irq(void)
{
}

void power_mgr_request_immediate_publish(void)
{
	emit_power();
}

void power_mgr_get_snapshot(struct watch_power_msg *out)
{
	if (out != NULL) {
		*out = sim_pwr;
	}
}

void power_mgr_enter_ship_mode(void)
{
	sim_audio_stop();
	printf("[SIM] >>> POWER OFF: Entered nPM1300 Ship Mode (~370 nA) <<<\n");
}

void power_mgr_reboot(void)
{
	printf("[SIM] >>> REBOOT: Cold-rebooting nRF54L15 <<<\n");
	feedback_mgr_play_morning_mood();
}

void sim_mocks_toggle_usb(void)
{
	sim_pwr.vbus_present = !sim_pwr.vbus_present;
	if (sim_pwr.vbus_present) {
		sim_pwr.chg_state = (sim_pwr.soc_pct >= 99.5f) ? WATCH_CHG_COMPLETE : WATCH_CHG_CC;
		sim_pwr.ibat_ma = (sim_pwr.chg_state == WATCH_CHG_CC) ? 94.0f : 0.0f;
	} else {
		sim_pwr.chg_state = WATCH_CHG_IDLE;
		sim_pwr.ibat_ma = -1.2f;
	}
	emit_power();
}

void sim_mocks_adjust_soc(int delta_pct)
{
	float s = sim_pwr.soc_pct + (float)delta_pct;

	if (s < 0.0f) {
		s = 0.0f;
	}
	if (s > 100.0f) {
		s = 100.0f;
	}
	sim_pwr.soc_pct = s;
	sim_pwr.vbat_v = 3.30f + 0.90f * (s / 100.0f);
	if (sim_pwr.vbus_present) {
		sim_pwr.chg_state = (s >= 99.5f) ? WATCH_CHG_COMPLETE : WATCH_CHG_CC;
		sim_pwr.ibat_ma = (sim_pwr.chg_state == WATCH_CHG_CC) ? 94.0f : 0.0f;
	}
	emit_power();
}

void sim_mocks_cycle_chg_state(void)
{
	if (!sim_pwr.vbus_present) {
		sim_pwr.vbus_present = true;
	}
	sim_pwr.chg_state = (enum watch_chg_state)(((int)sim_pwr.chg_state + 1) % 5);
	sim_pwr.ibat_ma = (sim_pwr.chg_state == WATCH_CHG_CC) ? 94.0f :
			  (sim_pwr.chg_state == WATCH_CHG_CV) ? 28.0f :
			  (sim_pwr.chg_state == WATCH_CHG_TRICKLE) ? 10.0f : 0.0f;
	emit_power();
}

/* =========================================================================
 * 5. Mock Time Manager (Seeded from Host Local Clock + Adjustable)
 * ========================================================================= */
static int64_t time_offset_sec;
static int16_t sim_tz_min;
static int last_published_min = -1;
static int64_t sim_subsec_until_ms;
static int64_t sim_last_subsec_pub_ms;

int time_mgr_init(void)
{
	return 0;
}

void time_mgr_get_now(struct watch_time_msg *out)
{
	time_mgr_get_now_precise(out, NULL);
}

void time_mgr_get_now_precise(struct watch_time_msg *out, uint8_t *tenth_out)
{
	if (out == NULL) {
		return;
	}
	struct timespec ts;

	clock_gettime(CLOCK_REALTIME, &ts);
	time_t t = ts.tv_sec + (time_t)time_offset_sec + (time_t)sim_tz_min * 60;
	struct tm lt;

	gmtime_r(&t, &lt);
	out->year = (uint16_t)(lt.tm_year + 1900);
	out->month = (uint8_t)(lt.tm_mon + 1);
	out->mday = (uint8_t)lt.tm_mday;
	out->wday = (uint8_t)lt.tm_wday;
	out->hour = (uint8_t)lt.tm_hour;
	out->min  = (uint8_t)lt.tm_min;
	out->sec  = (uint8_t)lt.tm_sec;
	out->minute_boundary = false;
	if (tenth_out != NULL) {
		*tenth_out = (uint8_t)((ts.tv_nsec / 100000000L) % 10L);
	}
}

void time_mgr_utc_sec_to_local(int64_t utc_sec, struct watch_time_msg *out)
{
	if (out == NULL) {
		return;
	}
	time_t t = (time_t)(utc_sec + (int64_t)sim_tz_min * 60LL);
	struct tm lt;

	gmtime_r(&t, &lt);
	out->year = (uint16_t)(lt.tm_year + 1900);
	out->month = (uint8_t)(lt.tm_mon + 1);
	out->mday = (uint8_t)lt.tm_mday;
	out->wday = (uint8_t)lt.tm_wday;
	out->hour = (uint8_t)lt.tm_hour;
	out->min = (uint8_t)lt.tm_min;
	out->sec = (uint8_t)lt.tm_sec;
	out->minute_boundary = false;
}

void time_mgr_trigger_subsec_10s(void)
{
	sim_subsec_until_ms = k_uptime_get() + 10000LL;
	sim_last_subsec_pub_ms = k_uptime_get();
}

void time_mgr_stop_subsec(void)
{
	sim_subsec_until_ms = 0;
}

bool time_mgr_is_subsec_active(void)
{
	return (sim_subsec_until_ms > 0) && (k_uptime_get() < sim_subsec_until_ms);
}

static void emit_time(bool boundary)
{
	union watch_zbus_msg_buf buf;

	time_mgr_get_now(&buf.time);
	buf.time.minute_boundary = boundary;
	last_published_min = (int)buf.time.min;
	sim_notify_event(WATCH_EVT_TIME, &buf);
}

int16_t time_mgr_get_tz_offset_min(void)
{
	return sim_tz_min;
}

enum watch_time_source time_mgr_get_source(void)
{
	return WATCH_TIME_SRC_BLE;
}

uint32_t time_mgr_get_unix_sec(void)
{
	int64_t ms = time_mgr_get_utc_epoch_ms();

	return (ms > 0) ? (uint32_t)(ms / 1000LL) : 0U;
}

int64_t time_mgr_get_utc_epoch_ms(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_REALTIME, &ts);
	return ((int64_t)ts.tv_sec + time_offset_sec) * 1000LL +
	       (int64_t)(ts.tv_nsec / 1000000L);
}

void time_mgr_get_local_time_info(int8_t *tz_15m_out, uint8_t *dst_15m_out)
{
	if (tz_15m_out != NULL) {
		*tz_15m_out = (int8_t)(sim_tz_min / 15);
	}
	if (dst_15m_out != NULL) {
		*dst_15m_out = 0U;
	}
}

int time_mgr_set_local_time_info(int8_t tz_15m, uint8_t dst_15m)
{
	sim_tz_min = (int16_t)(((int16_t)tz_15m + (int16_t)dst_15m) * 15);
	emit_time(true);
	return 0;
}

int time_mgr_set_tz_offset_min(int16_t offset_min)
{
	if (offset_min < -720) {
		offset_min = -720;
	}
	if (offset_min > 840) {
		offset_min = 840;
	}
	sim_tz_min = offset_min;
	emit_time(true);
	return 0;
}

int time_mgr_set_datetime(uint16_t year, uint8_t month, uint8_t mday,
			  uint8_t hour, uint8_t min, uint8_t sec)
{
	(void)year;
	(void)month;
	(void)mday;
	struct watch_time_msg cur;

	time_mgr_get_now(&cur);
	int64_t cur_day_s = (int64_t)cur.hour * 3600LL + (int64_t)cur.min * 60LL + (int64_t)cur.sec;
	int64_t new_day_s = (int64_t)hour * 3600LL + (int64_t)min * 60LL + (int64_t)sec;

	time_offset_sec += (new_day_s - cur_day_s);
	emit_time(true);
	return 0;
}

const char *time_mgr_wday_short(uint8_t wday)
{
	static const char *const names[7] = { "SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT" };

	return names[wday % 7U];
}

const char *time_mgr_month_short(uint8_t month)
{
	static const char *const names[12] = {
		"JAN", "FEB", "MAR", "APR", "MAY", "JUN",
		"JUL", "AUG", "SEP", "OCT", "NOV", "DEC"
	};

	if (month < 1U || month > 12U) {
		return "---";
	}
	return names[month - 1U];
}

void sim_mocks_advance_minute(void)
{
	struct watch_time_msg cur;

	time_mgr_get_now(&cur);
	time_offset_sec += 60LL - (int64_t)cur.sec;
	emit_time(true);
}

/* =========================================================================
 * 6. Mock Feedback Manager (5s Backlight + RGB/Brightness Debug + Sound)
 * ========================================================================= */
static bool sim_sound_en = true;
static enum watch_light_level sim_light_lvl = WATCH_LIGHT_MED;
static int64_t sim_bl_until_ms;
static bool sim_led_continuous;
static uint8_t sim_led_color_idx = 2U; /* Default preview in sim: ICE CYAN */
static uint8_t sim_led_bri_idx = 9U;   /* Default: 40% (102/255) */

struct sim_led_color_preset {
	const char *name;
	uint8_t lpm_col;
	uint8_t r0, g0, b0;
	uint8_t r1, g1, b1;
};

static const struct sim_led_color_preset sim_led_colors[WATCH_LED_COLOR_COUNT] = {
	[0]  = { "PURE WHITE", LPM_WHITE,   255, 255, 255, 255, 255, 255 },
	[1]  = { "WARM WHITE", LPM_YELLOW,  255, 185, 100, 255, 185, 100 },
	[2]  = { "ICE CYAN",   LPM_CYAN,      0, 255, 255,   0, 255, 255 },
	[3]  = { "RED",        LPM_RED,     255,   0,   0, 255,   0,   0 },
	[4]  = { "AMBER GOLD", LPM_YELLOW,  255, 130,   0, 255, 130,   0 },
	[5]  = { "YELLOW",     LPM_YELLOW,  255, 230,   0, 255, 230,   0 },
	[6]  = { "EMERALD",    LPM_GREEN,     0, 255,   0,   0, 255,   0 },
	[7]  = { "MINT",       LPM_GREEN,    50, 255, 140,  50, 255, 140 },
	[8]  = { "DEEP BLUE",  LPM_BLUE,      0,  40, 255,   0,  40, 255 },
	[9]  = { "PURPLE",     LPM_MAGENTA, 155,   0, 255, 155,   0, 255 },
	[10] = { "MAGENTA",    LPM_MAGENTA, 255,   0, 170, 255,   0, 170 },
	[11] = { "DUAL R+C",   LPM_RED,     255,   0,   0,   0, 255, 255 },
};

static const struct {
	uint8_t pct;
	uint8_t raw;
} sim_led_bri_steps[WATCH_LED_BRI_STEPS] = {
	[0]  = {   0U,   0U },
	[1]  = {   2U,   5U },
	[2]  = {   5U,  13U },
	[3]  = {   8U,  20U },
	[4]  = {  12U,  31U },
	[5]  = {  16U,  41U },
	[6]  = {  20U,  51U },
	[7]  = {  25U,  64U },
	[8]  = {  30U,  77U },
	[9]  = {  40U, 102U },
	[10] = {  50U, 128U },
	[11] = {  60U, 153U },
	[12] = {  70U, 179U },
	[13] = {  80U, 204U },
	[14] = {  90U, 230U },
	[15] = { 100U, 255U },
};

int feedback_mgr_init(void)
{
	return 0;
}

void feedback_mgr_trigger_backlight_5s(void)
{
	sim_bl_until_ms = k_uptime_get() + 5000LL;
	printf("[SIM] Backlight ON for 5s (%s @ %u%%)\n",
	       sim_led_colors[sim_led_color_idx].name,
	       (unsigned int)sim_led_bri_steps[sim_led_bri_idx].pct);
}

void feedback_mgr_backlight_off(void)
{
	sim_led_continuous = false;
	sim_bl_until_ms = 0;
}

bool feedback_mgr_is_backlight_on(void)
{
	if (sim_led_continuous && sim_led_bri_steps[sim_led_bri_idx].raw > 0U) {
		return true;
	}
	return (sim_bl_until_ms > 0) && (k_uptime_get() < sim_bl_until_ms);
}

bool feedback_mgr_is_backlight_popup_on(void)
{
	if (sim_led_continuous) {
		return false;
	}
	return (sim_bl_until_ms > 0) && (k_uptime_get() < sim_bl_until_ms);
}

enum watch_light_level feedback_mgr_get_light_level(void)
{
	return sim_light_lvl;
}

void feedback_mgr_cycle_light_level(void)
{
	sim_light_lvl = (enum watch_light_level)(((unsigned int)sim_light_lvl + 1U) %
						 (unsigned int)WATCH_LIGHT_COUNT);
	if (sim_light_lvl == WATCH_LIGHT_LOW) {
		sim_led_bri_idx = 5U;
	} else if (sim_light_lvl == WATCH_LIGHT_MED) {
		sim_led_bri_idx = 9U;
	} else {
		sim_led_bri_idx = 13U;
	}
	feedback_mgr_trigger_backlight_5s();
}

const char *feedback_mgr_light_level_str(enum watch_light_level lvl)
{
	switch (lvl) {
	case WATCH_LIGHT_LOW:  return "LOW";
	case WATCH_LIGHT_HIGH: return "HIGH";
	case WATCH_LIGHT_MED:
	default:               return "MED";
	}
}

void feedback_mgr_get_led_debug_state(struct watch_led_debug_state *out)
{
	if (out == NULL) {
		return;
	}
	const struct sim_led_color_preset *cp = &sim_led_colors[sim_led_color_idx];
	uint32_t scale = sim_led_bri_steps[sim_led_bri_idx].raw;

	out->color_idx = sim_led_color_idx;
	out->bri_idx = sim_led_bri_idx;
	out->bri_pct = sim_led_bri_steps[sim_led_bri_idx].pct;
	out->bri_raw = sim_led_bri_steps[sim_led_bri_idx].raw;
	out->color_name = cp->name;
	out->preview_lpm_color = cp->lpm_col;
	out->r0 = (uint8_t)(((uint32_t)cp->r0 * scale + 127U) / 255U);
	out->g0 = (uint8_t)(((uint32_t)cp->g0 * scale + 127U) / 255U);
	out->b0 = (uint8_t)(((uint32_t)cp->b0 * scale + 127U) / 255U);
	out->r1 = (uint8_t)(((uint32_t)cp->r1 * scale + 127U) / 255U);
	out->g1 = (uint8_t)(((uint32_t)cp->g1 * scale + 127U) / 255U);
	out->b1 = (uint8_t)(((uint32_t)cp->b1 * scale + 127U) / 255U);
	out->continuous_on = sim_led_continuous;
}

void feedback_mgr_step_led_color(int delta)
{
	int next = (int)sim_led_color_idx + delta;

	while (next < 0) {
		next += (int)WATCH_LED_COLOR_COUNT;
	}
	sim_led_color_idx = (uint8_t)((unsigned int)next % WATCH_LED_COLOR_COUNT);
}

void feedback_mgr_step_led_brightness(int delta)
{
	int count = (int)WATCH_LED_BRI_STEPS;
	int next = ((int)sim_led_bri_idx + delta) % count;

	if (next < 0) {
		next += count;
	}
	sim_led_bri_idx = (uint8_t)next;
}

void feedback_mgr_set_led_continuous(bool enable)
{
	sim_led_continuous = enable;
}

uint8_t feedback_mgr_color_preset_lpm(uint8_t color_idx)
{
	return sim_led_colors[color_idx % WATCH_LED_COLOR_COUNT].lpm_col;
}

static bool sim_quiet_en;
static uint16_t sim_quiet_start_min = 22U * 60U;
static uint16_t sim_quiet_end_min = 7U * 60U;

void feedback_mgr_set_quiet_hours(bool enabled, uint16_t start_min, uint16_t end_min)
{
	sim_quiet_en = enabled;
	sim_quiet_start_min = start_min;
	sim_quiet_end_min = end_min;
}

void feedback_mgr_get_quiet_hours(bool *enabled_out, uint16_t *start_min_out,
				  uint16_t *end_min_out)
{
	if (enabled_out != NULL) {
		*enabled_out = sim_quiet_en;
	}
	if (start_min_out != NULL) {
		*start_min_out = sim_quiet_start_min;
	}
	if (end_min_out != NULL) {
		*end_min_out = sim_quiet_end_min;
	}
}

bool feedback_mgr_is_quiet_hours_active(void)
{
	if (!sim_quiet_en || sim_quiet_start_min == sim_quiet_end_min) {
		return false;
	}
	struct watch_time_msg tm;

	time_mgr_get_now(&tm);
	uint16_t now_min = (uint16_t)tm.hour * 60U + (uint16_t)tm.min;

	if (sim_quiet_start_min < sim_quiet_end_min) {
		return (now_min >= sim_quiet_start_min) && (now_min < sim_quiet_end_min);
	}
	return (now_min >= sim_quiet_start_min) || (now_min < sim_quiet_end_min);
}

static bool sim_buzzer_dbg_active;
static uint16_t sim_buzzer_dbg_freq_hz = 4000U;

void feedback_mgr_get_buzzer_debug_state(struct watch_buzzer_debug_state *out)
{
	if (out == NULL) {
		return;
	}
	out->active = sim_buzzer_dbg_active;
	out->freq_hz = sim_buzzer_dbg_freq_hz;
	out->min_freq_hz = WATCH_BUZZER_MIN_HZ;
	out->max_freq_hz = WATCH_BUZZER_MAX_HZ;
	out->step_hz = WATCH_BUZZER_STEP_HZ;
}

void feedback_mgr_toggle_buzzer_debug(void)
{
	sim_audio_stop();
	sim_buzzer_dbg_active = !sim_buzzer_dbg_active;
	if (sim_buzzer_dbg_active) {
		sim_audio_play_tone(sim_buzzer_dbg_freq_hz, 300U, 0.50f);
	}
}

void feedback_mgr_step_buzzer_freq(int delta_steps)
{
	int32_t next = (int32_t)sim_buzzer_dbg_freq_hz +
		       (int32_t)delta_steps * (int32_t)WATCH_BUZZER_STEP_HZ;

	if (next < (int32_t)WATCH_BUZZER_MIN_HZ) {
		next = (int32_t)WATCH_BUZZER_MIN_HZ;
	}
	if (next > (int32_t)WATCH_BUZZER_MAX_HZ) {
		next = (int32_t)WATCH_BUZZER_MAX_HZ;
	}
	sim_buzzer_dbg_freq_hz = (uint16_t)next;
	if (sim_buzzer_dbg_active) {
		sim_audio_play_tone(sim_buzzer_dbg_freq_hz, 300U, 0.50f);
	}
}

void feedback_mgr_stop_buzzer_debug(void)
{
	sim_buzzer_dbg_active = false;
	sim_audio_stop();
}

bool feedback_mgr_get_sound_enabled(void)
{
	return sim_sound_en;
}

void feedback_mgr_toggle_sound(void)
{
	sim_sound_en = !sim_sound_en;
	if (!sim_sound_en) {
		sim_audio_stop();
	} else {
		feedback_mgr_click();
	}
}

void feedback_mgr_click(void)
{
	if (sim_sound_en) {
		sim_audio_play_tone(4000U, 10U, 0.15f);
	}
}

void feedback_mgr_chirp(void)
{
	if (sim_sound_en) {
		sim_audio_play_tone(4000U, 32U, 0.35f);
	}
}

void feedback_mgr_play_morning_mood(void)
{
	if (sim_sound_en) {
		printf("[SIM] Playing Grieg 'Morning Mood' (~10s)...\n");
		sim_audio_play_morning_mood();
	}
}

void feedback_mgr_play_tune(enum watch_tune_id tune)
{
	sim_audio_play_tune(tune);
}

void feedback_mgr_toggle_tune_play_pause(enum watch_tune_id tune)
{
	sim_audio_toggle_tune_play_pause(tune);
}

enum watch_tune_state feedback_mgr_get_tune_state(enum watch_tune_id *active_tune_out,
						  uint8_t *progress_pct_out)
{
	return sim_audio_get_tune_state(active_tune_out, progress_pct_out);
}

const char *feedback_mgr_tune_title(enum watch_tune_id tune)
{
	if ((unsigned int)tune >= (unsigned int)WATCH_TUNE_COUNT) {
		return "---";
	}
	return watch_tunes[tune].title;
}

void feedback_mgr_stop_melody(void)
{
	sim_audio_stop();
}

static bool sim_finding_watch;

void feedback_mgr_start_find_my_watch(enum watch_tune_id tune)
{
	sim_finding_watch = true;
	feedback_mgr_trigger_backlight_5s();
	sim_audio_play_tune(tune);
}

void feedback_mgr_start_urgent_notif(void)
{
	if (sim_sound_en) {
		sim_finding_watch = true;
		sim_audio_play_tune(WATCH_TUNE_MAX_4KHZ_LOUD);
	}
}

void feedback_mgr_stop_find_my_watch(void)
{
	sim_finding_watch = false;
	sim_audio_stop();
	feedback_mgr_backlight_off();
}

bool feedback_mgr_is_finding_watch(void)
{
	return sim_finding_watch;
}

/* =========================================================================
 * 7. Mock Sensor Manager (SHT41 + Interactive 9-Axis Synthetic IMU/Mag)
 * ========================================================================= */
static struct watch_sensor_msg sim_sensor = {
	.temp_c = 23.4f,
	.rh_pct = 48.0f,
	.steps = 3421U,
	.env_valid = true,
};

static struct sensor_bmi_debug_state sim_bmi_dbg;
static bool sim_bmi_seeded;
static uint8_t sim_bmi_inject_seq;

static void sim_bmi_push(uint8_t hour, uint8_t min, uint8_t sec,
			 enum sensor_bmi_evt_kind kind, uint8_t detail, uint32_t steps)
{
	if (sim_bmi_dbg.log_count > 0U) {
		uint8_t move = (sim_bmi_dbg.log_count < SENSOR_BMI_LOG_CAP)
				       ? sim_bmi_dbg.log_count
				       : (SENSOR_BMI_LOG_CAP - 1U);
		memmove(&sim_bmi_dbg.log[1], &sim_bmi_dbg.log[0],
			(size_t)move * sizeof(sim_bmi_dbg.log[0]));
	}
	sim_bmi_dbg.log[0].hour = hour;
	sim_bmi_dbg.log[0].min = min;
	sim_bmi_dbg.log[0].sec = sec;
	sim_bmi_dbg.log[0].kind = (uint8_t)kind;
	sim_bmi_dbg.log[0].detail = detail;
	sim_bmi_dbg.log[0].steps = steps;
	if (sim_bmi_dbg.log_count < SENSOR_BMI_LOG_CAP) {
		sim_bmi_dbg.log_count++;
	}
	sim_bmi_dbg.event_total++;
}

static void sim_bmi_seed_once(void)
{
	if (sim_bmi_seeded) {
		return;
	}
	sim_bmi_seeded = true;
	memset(&sim_bmi_dbg, 0, sizeof(sim_bmi_dbg));
	sim_bmi_dbg.wearable_ready = true;
	sim_bmi_dbg.steps = sim_sensor.steps;
	sim_bmi_dbg.activity = IMU_ACT_WALK;

	/* Seed chronological sample wearable events (oldest -> newest) */
	sim_bmi_push(14, 10, 02, SENSOR_BMI_EVT_BOOT, 1U, 3360U);
	sim_bmi_push(14, 15, 22, SENSOR_BMI_EVT_ACTIVITY, (uint8_t)IMU_ACT_WALK, 3380U);
	sim_bmi_push(14, 16, 48, SENSOR_BMI_EVT_STEPS, 0U, 3400U);
	sim_bmi_push(14, 18, 05, SENSOR_BMI_EVT_WRIST_WAKE, 0U, 3412U);
	sim_bmi_push(14, 18, 19, SENSOR_BMI_EVT_GESTURE, (uint8_t)IMU_GEST_FLICK_IN, 3418U);
	sim_bmi_push(14, 19, 04, SENSOR_BMI_EVT_GESTURE, (uint8_t)IMU_GEST_PIVOT_UP, 3421U);
}

void sensor_mgr_poll_bmi_now(void)
{
	sim_bmi_seed_once();
}

void sensor_mgr_set_night_suspend(bool suspend)
{
	printf("[SIM][SENS] BMI270 night suspend -> %s\n", suspend ? "ON" : "OFF");
}

void sensor_mgr_get_bmi_debug(struct sensor_bmi_debug_state *out)
{
	if (out == NULL) {
		return;
	}
	sim_bmi_seed_once();
	*out = sim_bmi_dbg;
}

void sim_mocks_inject_bmi_event(void)
{
	sim_bmi_seed_once();
	struct watch_time_msg tm;

	time_mgr_get_now(&tm);

	switch (sim_bmi_inject_seq % 5U) {
	case 0:
		sim_bmi_push(tm.hour, tm.min, tm.sec, SENSOR_BMI_EVT_WRIST_WAKE, 0U,
			     sim_sensor.steps);
		break;
	case 1:
		sim_bmi_push(tm.hour, tm.min, tm.sec, SENSOR_BMI_EVT_GESTURE,
			     (uint8_t)IMU_GEST_FLICK_OUT, sim_sensor.steps);
		break;
	case 2:
		sim_bmi_dbg.activity = IMU_ACT_RUN;
		sim_bmi_push(tm.hour, tm.min, tm.sec, SENSOR_BMI_EVT_ACTIVITY,
			     (uint8_t)IMU_ACT_RUN, sim_sensor.steps);
		break;
	case 3:
		sim_sensor.steps += 20U;
		sim_bmi_dbg.steps = sim_sensor.steps;
		sim_bmi_push(tm.hour, tm.min, tm.sec, SENSOR_BMI_EVT_STEPS, 0U, sim_sensor.steps);
		break;
	default:
		sim_bmi_dbg.activity = IMU_ACT_STILL;
		sim_bmi_push(tm.hour, tm.min, tm.sec, SENSOR_BMI_EVT_ACTIVITY,
			     (uint8_t)IMU_ACT_STILL, sim_sensor.steps);
		break;
	}
	sim_bmi_inject_seq++;

	union watch_zbus_msg_buf buf;

	buf.sensor = sim_sensor;
	sim_notify_event(WATCH_EVT_SENSOR, &buf);
}

void sensor_mgr_get_env_history(uint16_t span_min, struct sensor_env_history *out)
{
	if (out == NULL) {
		return;
	}
	memset(out, 0, sizeof(*out));
	out->span_min = (span_min == 0U) ? 15U : span_min;

	/* Simulate 8 hours of recorded history so 15M/1H/6H fill 100% and 24H shows partial right-anchored trace */
	const uint16_t sim_avail_min = 480U;
	uint16_t cov = (sim_avail_min < out->span_min) ? sim_avail_min : out->span_min;
	uint16_t max_intervals = (out->span_min <= 15U) ? 15U : 60U;
	uint16_t step_min = (out->span_min <= 60U) ? 1U : (uint16_t)(out->span_min / 60U);
	uint16_t pts = (uint16_t)(cov / step_min) + 1U;

	if (pts > (uint16_t)(max_intervals + 1U)) {
		pts = (uint16_t)(max_intervals + 1U);
	}

	float t_min = 999.0f, t_max = -999.0f;
	float h_min = 999.0f, h_max = -999.0f;

	for (uint16_t i = 0U; i < pts; i++) {
		/* Minutes ago from now (oldest = (pts - 1) * step_min, newest = 0) */
		float age_min = (float)((uint16_t)(pts - 1U - i) * step_min);
		float phase_day = (age_min / 1440.0f) * 6.2831853f;
		float phase_hr  = (age_min / 60.0f) * 6.2831853f;

		float tc = sim_sensor.temp_c - 2.6f * sinf(phase_day) + 0.35f * sinf(phase_hr * 1.5f);
		float rh = sim_sensor.rh_pct + 8.5f * sinf(phase_day) - 1.8f * sinf(phase_hr * 1.2f);
		out->temp_c[i] = tc;
		out->rh_pct[i] = rh;
		if (tc < t_min) {
			t_min = tc;
		}
		if (tc > t_max) {
			t_max = tc;
		}
		if (rh < h_min) {
			h_min = rh;
		}
		if (rh > h_max) {
			h_max = rh;
		}
	}

	out->count = pts;
	out->covered_min = (pts > 1U) ? (uint16_t)((pts - 1U) * step_min) : 0U;
	out->temp_min = t_min;
	out->temp_max = t_max;
	out->rh_min = h_min;
	out->rh_max = h_max;
}

void sensor_mgr_get_batt_history(uint16_t span_min, struct sensor_batt_history *out)
{
	if (out == NULL) {
		return;
	}
	memset(out, 0, sizeof(*out));
	out->span_min = (span_min == 0U) ? 15U : span_min;

	const uint16_t sim_avail_min = 480U;
	uint16_t cov = (sim_avail_min < out->span_min) ? sim_avail_min : out->span_min;
	uint16_t max_intervals = (out->span_min <= 15U) ? 15U : 60U;
	uint16_t step_min = (out->span_min <= 60U) ? 1U : (uint16_t)(out->span_min / 60U);
	uint16_t pts = (uint16_t)(cov / step_min) + 1U;

	if (pts > (uint16_t)(max_intervals + 1U)) {
		pts = (uint16_t)(max_intervals + 1U);
	}

	float s_min = 100.0f, s_max = 0.0f;

	for (uint16_t i = 0U; i < pts; i++) {
		float age_min = (float)((uint16_t)(pts - 1U - i) * step_min);
		/* Simulate gentle discharge slope (~1.2% per hour) leading to current SoC */
		float soc = sim_pwr.soc_pct + (age_min / 60.0f) * 1.2f;

		if (soc < 0.0f) {
			soc = 0.0f;
		}
		if (soc > 100.0f) {
			soc = 100.0f;
		}
		out->soc_pct[i] = soc;
		if (soc < s_min) {
			s_min = soc;
		}
		if (soc > s_max) {
			s_max = soc;
		}
	}

	out->count = pts;
	out->covered_min = (pts > 1U) ? (uint16_t)((pts - 1U) * step_min) : 0U;
	out->soc_min = s_min;
	out->soc_max = s_max;
}

static bool cube_autospin = true;
static bool cube_dragging;
static float drag_gx, drag_gy, drag_gz;
static bool sim_compass_fast_poll;
static int64_t sim_last_compass_poll_ms;

int sensor_mgr_init(void)
{
	return 0;
}

void sensor_mgr_acquire(uint32_t lease_mask)
{
	(void)lease_mask;
}

void sensor_mgr_release(uint32_t lease_mask)
{
	(void)lease_mask;
}

void sensor_mgr_set_compass_fast_poll(bool enable)
{
	sim_compass_fast_poll = enable;
	sim_last_compass_poll_ms = k_uptime_get();
}

void sensor_mgr_get_snapshot(struct watch_sensor_msg *out)
{
	if (out != NULL) {
		*out = sim_sensor;
	}
}

bool sensor_mgr_get_cached_temp_c(float *out_temp_c)
{
	if (out_temp_c != NULL) {
		*out_temp_c = sim_sensor.temp_c;
	}
	return sim_sensor.env_valid;
}

void sim_mocks_set_cube_drag_gyro(float gx_rads, float gy_rads, float gz_rads, bool dragging)
{
	drag_gx = gx_rads;
	drag_gy = gy_rads;
	drag_gz = gz_rads;
	cube_dragging = dragging;
}

void sim_mocks_toggle_cube_autospin(void)
{
	cube_autospin = !cube_autospin;
	printf("[SIM] 3D Cube auto-spin: %s\n", cube_autospin ? "ON" : "OFF");
}

int sensor_mgr_read_9dof_fast(struct imu_9dof_sample *out)
{
	if (out == NULL) {
		return -1;
	}

	float t = (float)k_uptime_get() * 0.001f;

	if (cube_dragging) {
		out->gx_rads = drag_gx;
		out->gy_rads = drag_gy;
		out->gz_rads = drag_gz;
		/* Neutral gravity vector while dragging so mouse rotation stays responsive */
		out->ax_ms2 = 0.0f;
		out->ay_ms2 = 0.0f;
		out->az_ms2 = 0.0f;
	} else if (cube_autospin) {
		float pitch = 0.65f * sinf(t * 0.9f);
		float roll  = 0.75f * cosf(t * 0.7f);

		out->ax_ms2 = 9.81f * sinf(roll);
		out->ay_ms2 = 9.81f * sinf(pitch) * cosf(roll);
		out->az_ms2 = 9.81f * cosf(pitch) * cosf(roll);
		out->gx_rads = 0.45f * cosf(t * 0.9f);
		out->gy_rads = -0.50f * sinf(t * 0.7f);
		out->gz_rads = 0.85f;
	} else {
		out->ax_ms2 = 0.0f;
		out->ay_ms2 = 0.0f;
		out->az_ms2 = 9.81f;
		out->gx_rads = 0.0f;
		out->gy_rads = 0.0f;
		out->gz_rads = 0.0f;
	}

	out->mx_ut = 22.0f * cosf(t * 0.85f);
	out->my_ut = 22.0f * sinf(t * 0.85f);
	out->mz_ut = -41.0f;
	out->mag_valid = true;
	return 0;
}

void sim_mocks_init(void)
{
	ensure_boot_ts();
	(void)sports_mgr_init();
	sports_mgr_on_flash_log_ready();
	(void)hr_mgr_init();
	struct watch_time_msg tm;

	time_mgr_get_now(&tm);
	last_published_min = (int)tm.min;
	media_app_load_demo_state();
	weather_app_handle_wire_meta(
		"21:-19:69:19:20:14:1795467435:partly-cloudy-night|Greater London|Mostly cloudy tonight and tomorrow evening.|Partly cloudy for the hour.|23:18:0:9");
	weather_app_load_demo_radar(
		sim_weather_radar_4bpp, sizeof(sim_weather_radar_4bpp), 1795467435U);
}

void sim_mocks_tick(void)
{
	struct watch_time_msg tm;
	int64_t now_ms = k_uptime_get();

	time_mgr_get_now(&tm);
	if ((int)tm.min != last_published_min) {
		emit_time(true);
	} else if (sim_subsec_until_ms > 0) {
		if (now_ms >= sim_subsec_until_ms) {
			sim_subsec_until_ms = 0;
			emit_time(false);
		} else if ((now_ms - sim_last_subsec_pub_ms) >= 100LL) {
			sim_last_subsec_pub_ms = now_ms;
			emit_time(false);
		}
	}
	if (sim_ble_fast_poll && (now_ms - sim_last_ble_poll_ms) >= 500LL) {
		sim_last_ble_poll_ms = now_ms;
		sim_ble_push_next_rssi();
		emit_ble();
	}
	if (sim_compass_fast_poll && (now_ms - sim_last_compass_poll_ms) >= 50LL) {
		sim_last_compass_poll_ms = now_ms;
		union watch_zbus_msg_buf buf;

		buf.sensor = sim_sensor;
		sim_notify_event(WATCH_EVT_SENSOR, &buf);
	}
	if (sim_radar_tx_active && (now_ms - sim_last_radar_chunk_ms) >= 35LL) {
		sim_last_radar_chunk_ms = now_ms;
		uint8_t pkt[4U + 2U * WEATHER_RADAR_ROW_BYTES];
		uint16_t rows = (sim_radar_tx_row + 2U <= WEATHER_RADAR_H)
			? 2U
			: (uint16_t)(WEATHER_RADAR_H - sim_radar_tx_row);

		pkt[0] = 'R';
		pkt[1] = 'A';
		pkt[2] = 'D';
		pkt[3] = (uint8_t)sim_radar_tx_row;
		memcpy(&pkt[4],
		       &sim_weather_radar_4bpp[sim_radar_tx_row * WEATHER_RADAR_ROW_BYTES],
		       rows * WEATHER_RADAR_ROW_BYTES);
		(void)weather_app_handle_radar_chunk(pkt, 4U + rows * WEATHER_RADAR_ROW_BYTES);
		sim_radar_tx_row = (uint16_t)(sim_radar_tx_row + rows);
		if (sim_radar_tx_row >= WEATHER_RADAR_H) {
			sim_radar_tx_active = false;
		}
		emit_time(false);
	}

	/* Mock Polar H9 scanner, connection progression, and 1 Hz HR notifications */
	if (sim_hr.state == WATCH_HR_STATE_SCANNING) {
		int64_t scan_el = now_ms - sim_hr_scan_start_ms;

		if (scan_el >= 500LL && sim_hr_scan_count < 2U) {
			sim_mocks_hr_populate_scan_now();
		} else if (scan_el >= 30000LL) {
			hr_mgr_stop_scan();
		}
	} else if (sim_hr.state == WATCH_HR_STATE_CONNECTING) {
		if ((now_ms - sim_hr_conn_start_ms) >= 900LL) {
			uint16_t bpm = (sim_hr_manual_bpm > 0)
				? (uint16_t)sim_hr_manual_bpm
				: (sports_mgr_is_active() ? 148U : 72U);

			sim_hr_has_saved = true;
			sim_hr.state = WATCH_HR_STATE_CONNECTED;
			sim_hr.bpm = bpm;
			sim_hr.batt_pct = 87U;
			sim_hr.contact_supported = true;
			sim_hr.contact_detected = true;
			sim_hr_last_sample_ms = now_ms;
			sim_hr_force_solid_beat = false;
			sim_hr_update_beat_period(bpm, now_ms);
			emit_hr();
		}
	} else if (sim_hr.state == WATCH_HR_STATE_CONNECTED) {
		if ((now_ms - sim_hr_last_sample_ms) >= 1000LL) {
			sim_hr_last_sample_ms = now_ms;
			float t = (float)now_ms * 0.001f;
			int base = (sim_hr_manual_bpm > 0)
				? sim_hr_manual_bpm
				: (sports_mgr_is_active() ? 148 : 72);
			int jitter = (int)lroundf(4.0f * sinf(t * 0.35f) + 1.5f * cosf(t * 1.1f));

			sim_hr.bpm = (uint16_t)CLAMP(base + jitter, 40, 210);
			sim_hr_update_beat_period(sim_hr.bpm, now_ms);
			sports_mgr_on_hr_sample(sim_hr.bpm, true);
			emit_hr();
		}
	}
	sports_mgr_tick();
}

/* =========================================================================
 * 7. Mock Build Info & LittleFS Flash Log Storage Stats
 * ========================================================================= */
#ifndef SW_GIT_HASH
#define SW_GIT_HASH "sim000"
#endif

#ifndef SW_BUILD_TIME
#define SW_BUILD_TIME "2026-11-21 22:35"
#endif

const char *build_info_git_hash(void)
{
	return SW_GIT_HASH;
}

const char *build_info_build_time(void)
{
	return SW_BUILD_TIME;
}

void flash_log_get_info(struct flash_log_info *out)
{
	if (out == NULL) {
		return;
	}
	out->ready = true;
	out->mounting = false;
	out->boot_id = 4U;
	out->file_count = 14U;
	out->max_files = 384U;
	out->active_file_seq = 0U;
	out->active_file_bytes = 24576U;
	out->total_log_bytes = 819200U;  /* ~800 KB across 14 HSSF segments */
	out->fs_used_kb = 832U;
	out->fs_total_kb = 16384U;
	out->record_count = 1842U;
	out->buffered_bytes = 390U;
}

void flash_log_refresh_stats(void)
{
}

int flash_log_append_sports_event(uint32_t session_id, const char *event)
{
	printf("[SIM][HSSF] rec_19 sports_session_event: sid=%u event=%s\n",
	       (unsigned int)session_id, (event != NULL) ? event : "");
	return 0;
}

int flash_log_append_sports_hr(uint32_t session_id, uint8_t avg_bpm,
			       uint8_t min_bpm, uint8_t max_bpm, uint8_t samples)
{
	printf("[SIM][HSSF] rec_20 sports_session_hr: sid=%u avg=%u min=%u max=%u samples=%u\n",
	       (unsigned int)session_id, (unsigned int)avg_bpm,
	       (unsigned int)min_bpm, (unsigned int)max_bpm, (unsigned int)samples);
	return 0;
}

static void sim_build_sports_session(struct sports_history_entry *out,
				     uint32_t sid, int64_t start_utc_sec,
				     uint32_t dur_sec, int profile)
{
	memset(out, 0, sizeof(*out));
	out->session_id = sid;
	out->start_utc_sec = start_utc_sec;
	out->duration_sec = dur_sec;

	if (profile < 0) {
		/* No-HR workout */
		return;
	}

	const uint8_t npts = 48U;
	uint32_t sum = 0U;
	uint8_t mn = 255U;
	uint8_t mx = 0U;

	for (uint8_t i = 0U; i < npts; i++) {
		float f = (float)i / (float)(npts - 1U);
		float bpm_f = 140.0f;

		if (profile == 0) {
			/* Tempo run: warmup -> cruise -> final kick -> cooldown */
			if (f < 0.16f) {
				bpm_f = 118.0f + (f / 0.16f) * 34.0f;
			} else if (f < 0.78f) {
				bpm_f = 154.0f + 7.0f * sinf((f - 0.16f) * 14.0f) +
					6.0f * ((f - 0.16f) / 0.62f);
			} else if (f < 0.90f) {
				bpm_f = 164.0f + ((f - 0.78f) / 0.12f) * 12.0f;
			} else {
				bpm_f = 176.0f - ((f - 0.90f) / 0.10f) * 40.0f;
			}
		} else if (profile == 1) {
			/* HIIT intervals: 6 crisp peaks between 126 and 184 BPM */
			float wave = sinf(f * 6.0f * 6.2831853f - 1.2f);

			bpm_f = 152.0f + 26.0f * wave + 6.0f * f;
		} else if (profile == 2) {
			/* Steady long run with gradual cardiac drift */
			bpm_f = 136.0f + 20.0f * f + 3.5f * sinf(f * 18.0f);
		} else {
			/* Easy recovery jog */
			bpm_f = 124.0f + 14.0f * sinf(f * 3.1415926f) + 3.0f * cosf(f * 12.0f);
		}

		uint8_t bpm = (uint8_t)CLAMP((int)lroundf(bpm_f), 50, 210);

		out->hr_points[i] = bpm;
		if (bpm < mn) {
			mn = bpm;
		}
		if (bpm > mx) {
			mx = bpm;
		}
		sum += bpm;
	}

	out->hr_point_count = npts;
	out->avg_bpm = (uint8_t)CLAMP((sum + npts / 2U) / npts, 1U, 255U);
	out->min_bpm = mn;
	out->max_bpm = mx;
	out->hr_samples = (dur_sec > UINT16_MAX) ? UINT16_MAX : (uint16_t)dur_sec;
}

size_t flash_log_load_sports_history(struct sports_history_entry *out, size_t max_entries)
{
	if (out == NULL || max_entries == 0U) {
		return 0U;
	}

	int64_t now_s = time_mgr_get_utc_epoch_ms() / 1000LL;
	/* Fixed clean daytime offsets before now so dates & times look realistic */
	const struct {
		uint32_t sid;
		int64_t  ago_sec;
		uint32_t dur_sec;
		int      profile;
	} demos[] = {
		{ 14U,   10800LL, 2535U,  0 }, /* 42:15 Tempo Run, 3h ago */
		{ 13U,   97200LL, 1120U,  1 }, /* 18:40 HIIT Intervals, yesterday */
		{ 12U,  262800LL, 3860U,  2 }, /* 1:04:20 Long Run, 3 days ago */
		{ 11U,  439200LL, 1490U,  3 }, /* 24:50 Easy Jog, 5 days ago */
		{ 10U,  612000LL,  910U, -1 }, /* 15:10 Strength (No HR), 7 days ago */
	};

	size_t n = (ARRAY_SIZE(demos) < max_entries) ? ARRAY_SIZE(demos) : max_entries;

	for (size_t i = 0U; i < n; i++) {
		sim_build_sports_session(&out[i], demos[i].sid,
					 now_s - demos[i].ago_sec,
					 demos[i].dur_sec, demos[i].profile);
	}
	return n;
}

int flash_log_save_sports_history(const struct sports_history_entry *entries, size_t count)
{
	(void)entries;
	printf("[SIM][LFS] Saved %u recent sports session(s) to /lfs/sports_hist.bin\n",
	       (unsigned int)count);
	return 0;
}

bool flash_log_load_moon_bitmap(uint8_t *bitmap_out, size_t bitmap_len, uint32_t *yyyymmdd_out)
{
	(void)bitmap_out;
	(void)bitmap_len;
	(void)yyyymmdd_out;
	return false;
}

int flash_log_save_moon_bitmap(const uint8_t *bitmap, size_t bitmap_len, uint32_t yyyymmdd)
{
	(void)bitmap;
	printf("[SIM][LFS] Saved moon bitmap (%u B, date=%u) to /lfs/moon.bin\n",
	       (unsigned int)bitmap_len, (unsigned int)yyyymmdd);
	return 0;
}
