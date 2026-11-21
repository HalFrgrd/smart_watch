/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Host Simulator Mock Managers (`ble_mgr`, `power_mgr`, `time_mgr`, `feedback_mgr`,
 * `sensor_mgr`) + Auto-Sorted Watch App Registry + Monotonic Kernel Time Shim.
 */

#define _POSIX_C_SOURCE 200809L

#include "sim_internal.h"
#include "managers/ble_mgr.h"
#include "managers/feedback_mgr.h"
#include "managers/power_mgr.h"
#include "managers/sensor_mgr.h"
#include "managers/time_mgr.h"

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

void ble_mgr_set_power_state(enum watch_power_state pwr_state)
{
	sim_ble.fast_gear = (pwr_state == WATCH_POWER_USB_DOCKED);
}

void ble_mgr_notify_battery_level(uint8_t soc_pct)
{
	(void)soc_pct;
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
static int last_published_min = -1;

int time_mgr_init(void)
{
	return 0;
}

void time_mgr_get_now(struct watch_time_msg *out)
{
	if (out == NULL) {
		return;
	}
	time_t t = time(NULL) + (time_t)time_offset_sec;
	struct tm lt;

	localtime_r(&t, &lt);
	out->year = (uint16_t)(lt.tm_year + 1900);
	out->month = (uint8_t)(lt.tm_mon + 1);
	out->mday = (uint8_t)lt.tm_mday;
	out->wday = (uint8_t)lt.tm_wday;
	out->hour = (uint8_t)lt.tm_hour;
	out->min  = (uint8_t)lt.tm_min;
	out->sec  = (uint8_t)lt.tm_sec;
	out->minute_boundary = false;
}

static void emit_time(bool boundary)
{
	union watch_zbus_msg_buf buf;

	time_mgr_get_now(&buf.time);
	buf.time.minute_boundary = boundary;
	last_published_min = (int)buf.time.min;
	sim_notify_event(WATCH_EVT_TIME, &buf);
}

void time_mgr_step_hour(int delta)
{
	time_offset_sec += (int64_t)delta * 3600LL;
	emit_time(true);
}

void time_mgr_step_minute(int delta)
{
	struct watch_time_msg cur;

	time_mgr_get_now(&cur);
	time_offset_sec += (int64_t)delta * 60LL - (int64_t)cur.sec;
	emit_time(true);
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
	time_mgr_step_minute(1);
}

/* =========================================================================
 * 6. Mock Feedback Manager (5s Backlight + Sound)
 * ========================================================================= */
static bool sim_sound_en = true;
static enum watch_light_level sim_light_lvl = WATCH_LIGHT_MED;
static int64_t sim_bl_until_ms;

int feedback_mgr_init(void)
{
	return 0;
}

void feedback_mgr_trigger_backlight_5s(void)
{
	sim_bl_until_ms = k_uptime_get() + 5000LL;
	printf("[SIM] Backlight ON for 5s (%s)\n", feedback_mgr_light_level_str(sim_light_lvl));
}

void feedback_mgr_backlight_off(void)
{
	sim_bl_until_ms = 0;
}

bool feedback_mgr_is_backlight_on(void)
{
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

void feedback_mgr_stop_melody(void)
{
	sim_audio_stop();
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

static bool cube_autospin = true;
static bool cube_dragging;
static float drag_gx, drag_gy, drag_gz;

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
	struct watch_time_msg tm;

	time_mgr_get_now(&tm);
	last_published_min = (int)tm.min;
}

void sim_mocks_tick(void)
{
	struct watch_time_msg tm;

	time_mgr_get_now(&tm);
	if ((int)tm.min != last_published_min) {
		emit_time(true);
	}
}
