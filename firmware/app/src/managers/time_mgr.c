/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Wall-Clock Calendar Manager (32.768 kHz LFXO GRTC + RRAM Persistence)
 */

#include "managers/time_mgr.h"
#include "managers/flash_log.h"
#include "managers/sensor_mgr.h"

#include <zephyr/kernel.h>
#include <zephyr/settings/settings.h>
#include <zephyr/sys/util.h>

#define TIME_SETTINGS_KEY "sw/epoch_s"
#define TZ_SETTINGS_KEY   "sw/tz_info"

/* Default boot date: 2026-11-21 12:00:00 UTC (1795262400) */
#define DEFAULT_BOOT_EPOCH_SEC 1795262400LL

struct persisted_tz_info {
	int8_t  tz_15m;  /* BLE 0x2A0F Time Zone: -48..+56 (15-min steps from UTC) */
	uint8_t dst_15m; /* BLE 0x2A0F DST Offset: 0, 2, 4, 8 (15-min steps) */
};

static K_MUTEX_DEFINE(time_mutex);
static int64_t base_epoch_us = DEFAULT_BOOT_EPOCH_SEC * 1000000LL; /* Always strictly UTC (us) */
static int64_t base_uptime_us;
static enum watch_time_source cur_time_src = WATCH_TIME_SRC_UNSET;
static int8_t cur_tz_15m;   /* Default: 0 (UTC / UK GMT) */
static uint8_t cur_dst_15m; /* Default: 0 (Standard Time) */
static int64_t subsec_until_ms;
static int64_t last_saved_epoch_s;

static inline int64_t now_uptime_us(void)
{
	return (int64_t)k_ticks_to_us_near64((uint64_t)k_uptime_ticks());
}

static int16_t local_offset_min_locked(void)
{
	return (int16_t)(((int16_t)cur_tz_15m + (int16_t)cur_dst_15m) * 15);
}

static void minute_tick_work_fn(struct k_work *work);
static void subsec_tick_work_fn(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(minute_tick_work, minute_tick_work_fn);
static K_WORK_DELAYABLE_DEFINE(subsec_tick_work, subsec_tick_work_fn);

static bool is_leap_year(uint16_t y)
{
	return ((y % 4U) == 0U && (y % 100U) != 0U) || ((y % 400U) == 0U);
}

static uint8_t days_in_month(uint16_t y, uint8_t m)
{
	static const uint8_t mdays[12] = {
		31U, 28U, 31U, 30U, 31U, 30U, 31U, 31U, 30U, 31U, 30U, 31U
	};

	if (m < 1U || m > 12U) {
		return 30U;
	}
	if (m == 2U && is_leap_year(y)) {
		return 29U;
	}
	return mdays[m - 1U];
}

/* Civil calendar <-> Unix seconds (Howard Hinnant algorithm, exact 1970..2099+) */
static void epoch_sec_to_calendar(int64_t epoch_s, struct watch_time_msg *out)
{
	if (epoch_s < 0) {
		epoch_s = 0;
	}

	int64_t days = epoch_s / 86400LL;
	int64_t rem  = epoch_s % 86400LL;

	out->hour = (uint8_t)(rem / 3600LL);
	rem %= 3600LL;
	out->min  = (uint8_t)(rem / 60LL);
	out->sec  = (uint8_t)(rem % 60LL);
	out->wday = (uint8_t)((days + 4LL) % 7LL); /* 1970-01-01 was Thursday (4) */

	int64_t z = days + 719468LL;
	int64_t era = (z >= 0 ? z : z - 146096LL) / 146097LL;
	uint32_t doe = (uint32_t)(z - era * 146097LL);
	uint32_t yoe = (doe - doe / 1460U + doe / 36524U - doe / 146096U) / 365U;
	int64_t y = (int64_t)yoe + era * 400LL;
	uint32_t doy = doe - (365U * yoe + yoe / 4U - yoe / 100U);
	uint32_t mp = (5U * doy + 2U) / 153U;
	uint32_t d = doy - (153U * mp + 2U) / 5U + 1U;
	uint32_t m = mp + (mp < 10U ? 3U : (uint32_t)-9);

	y += (m <= 2U) ? 1LL : 0LL;

	out->year  = (uint16_t)CLAMP(y, 2000LL, 2099LL);
	out->month = (uint8_t)CLAMP(m, 1U, 12U);
	out->mday  = (uint8_t)CLAMP(d, 1U, 31U);
}

static int64_t calendar_to_epoch_sec(uint16_t year, uint8_t month, uint8_t mday,
				     uint8_t hour, uint8_t min, uint8_t sec)
{
	int64_t y = (int64_t)year - ((month <= 2U) ? 1LL : 0LL);
	int64_t era = (y >= 0 ? y : y - 399LL) / 400LL;
	uint32_t yoe = (uint32_t)(y - era * 400LL);
	uint32_t m_adj = (month > 2U) ? (uint32_t)(month - 3U) : (uint32_t)(month + 9U);
	uint32_t doy = (153U * m_adj + 2U) / 5U + (uint32_t)mday - 1U;
	uint32_t doe = yoe * 365U + yoe / 4U - yoe / 100U + doy;
	int64_t days = era * 146097LL + (int64_t)doe - 719468LL;

	return days * 86400LL + (int64_t)hour * 3600LL + (int64_t)min * 60LL + (int64_t)sec;
}

static int64_t current_epoch_us_locked(void)
{
	return base_epoch_us + (now_uptime_us() - base_uptime_us);
}

static int64_t current_epoch_ms_locked(void)
{
	return current_epoch_us_locked() / 1000LL;
}

static void save_epoch_setting(int64_t epoch_s)
{
	if (!IS_ENABLED(CONFIG_SETTINGS) || epoch_s == last_saved_epoch_s) {
		return;
	}
	if (settings_save_one(TIME_SETTINGS_KEY, &epoch_s, sizeof(epoch_s)) == 0) {
		last_saved_epoch_s = epoch_s;
	}
}

static void schedule_next_minute_locked(void)
{
	int64_t ep_ms = current_epoch_ms_locked();
	int64_t into_min_ms = ep_ms % 60000LL;

	if (into_min_ms < 0) {
		into_min_ms += 60000LL;
	}

	/* Land 10 ms past exact :00 second rollover so integer minute is guaranteed incremented */
	uint32_t wait_ms = (uint32_t)(60000LL - into_min_ms) + 10U;

	(void)k_work_reschedule(&minute_tick_work, K_MSEC(wait_ms));
}

static void publish_now(bool is_minute_boundary)
{
	struct watch_time_msg msg;

	time_mgr_get_now(&msg);
	msg.minute_boundary = is_minute_boundary;
	(void)zbus_chan_pub(&chan_time, &msg, K_MSEC(20));
}

static void minute_tick_work_fn(struct k_work *work)
{
	ARG_UNUSED(work);

	(void)k_mutex_lock(&time_mutex, K_FOREVER);
	schedule_next_minute_locked();
	(void)k_mutex_unlock(&time_mutex);

	/* Keep cumulative daily step counter aligned on midnight calendar rollover */
	sensor_mgr_notify_date_changed();
	publish_now(true);
}

static void subsec_tick_work_fn(struct k_work *work)
{
	ARG_UNUSED(work);

	(void)k_mutex_lock(&time_mutex, K_FOREVER);
	int64_t now_up = k_uptime_get();
	bool still_active = (subsec_until_ms > 0) && (now_up < subsec_until_ms);

	if (still_active) {
		int64_t ep_ms = current_epoch_ms_locked();
		int64_t into_tenth_ms = ep_ms % 100LL;

		if (into_tenth_ms < 0) {
			into_tenth_ms += 100LL;
		}
		uint32_t wait_ms = (uint32_t)(100LL - into_tenth_ms) + 2U;

		(void)k_work_reschedule(&subsec_tick_work, K_MSEC(wait_ms));
	} else {
		subsec_until_ms = 0;
	}
	(void)k_mutex_unlock(&time_mutex);

	/* Publish chan_time so watchface updates 0.1s readout (or clears it on final tick) */
	publish_now(false);
}

int time_mgr_init(void)
{
	(void)k_mutex_lock(&time_mutex, K_FOREVER);
	base_uptime_us = now_uptime_us();

	if (IS_ENABLED(CONFIG_SETTINGS)) {
		int64_t saved_sec = 0;
		ssize_t len = settings_load_one(TIME_SETTINGS_KEY, &saved_sec, sizeof(saved_sec));

		if (len == (ssize_t)sizeof(saved_sec) && saved_sec > DEFAULT_BOOT_EPOCH_SEC) {
			base_epoch_us = saved_sec * 1000000LL;
			last_saved_epoch_s = saved_sec;
			cur_time_src = WATCH_TIME_SRC_RTC;
		}

		struct persisted_tz_info tz = { 0 };

		if (settings_load_one(TZ_SETTINGS_KEY, &tz, sizeof(tz)) == (ssize_t)sizeof(tz)) {
			if (tz.tz_15m >= -48 && tz.tz_15m <= 56 &&
			    (tz.dst_15m == 0U || tz.dst_15m == 2U ||
			     tz.dst_15m == 4U || tz.dst_15m == 8U)) {
				cur_tz_15m = tz.tz_15m;
				cur_dst_15m = tz.dst_15m;
			}
		}
	}

	schedule_next_minute_locked();
	(void)k_mutex_unlock(&time_mutex);

	publish_now(true);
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

	(void)k_mutex_lock(&time_mutex, K_FOREVER);
	int64_t utc_ms = current_epoch_ms_locked();
	int64_t local_ms = utc_ms + (int64_t)local_offset_min_locked() * 60000LL;

	(void)k_mutex_unlock(&time_mutex);

	int64_t local_s = local_ms / 1000LL;
	int64_t rem_ms = local_ms % 1000LL;

	if (rem_ms < 0) {
		rem_ms += 1000LL;
		local_s -= 1LL;
	}
	if (tenth_out != NULL) {
		*tenth_out = (uint8_t)(rem_ms / 100LL);
	}

	epoch_sec_to_calendar(local_s, out);
	out->minute_boundary = false;
}

void time_mgr_trigger_subsec_10s(void)
{
	(void)k_mutex_lock(&time_mutex, K_FOREVER);
	subsec_until_ms = k_uptime_get() + 10000LL;
	int64_t ep_ms = current_epoch_ms_locked();
	int64_t into_tenth_ms = ep_ms % 100LL;

	if (into_tenth_ms < 0) {
		into_tenth_ms += 100LL;
	}
	uint32_t wait_ms = (uint32_t)(100LL - into_tenth_ms) + 2U;

	(void)k_work_reschedule(&subsec_tick_work, K_MSEC(wait_ms));
	(void)k_mutex_unlock(&time_mutex);
}

void time_mgr_stop_subsec(void)
{
	(void)k_mutex_lock(&time_mutex, K_FOREVER);
	subsec_until_ms = 0;
	(void)k_work_cancel_delayable(&subsec_tick_work);
	(void)k_mutex_unlock(&time_mutex);
}

bool time_mgr_is_subsec_active(void)
{
	(void)k_mutex_lock(&time_mutex, K_FOREVER);
	bool active = (subsec_until_ms > 0) && (k_uptime_get() < subsec_until_ms);

	(void)k_mutex_unlock(&time_mutex);
	return active;
}

enum watch_time_source time_mgr_get_source(void)
{
	(void)k_mutex_lock(&time_mutex, K_FOREVER);
	enum watch_time_source s = cur_time_src;

	(void)k_mutex_unlock(&time_mutex);
	return s;
}

uint32_t time_mgr_get_unix_sec(void)
{
	(void)k_mutex_lock(&time_mutex, K_FOREVER);
	enum watch_time_source s = cur_time_src;
	int64_t ep_s = current_epoch_ms_locked() / 1000LL;

	(void)k_mutex_unlock(&time_mutex);

	if (s == WATCH_TIME_SRC_UNSET || ep_s <= 0) {
		return 0U;
	}
	return (uint32_t)ep_s;
}

int64_t time_mgr_get_uptime_us(void)
{
	return now_uptime_us();
}

int64_t time_mgr_get_utc_epoch_ms(void)
{
	(void)k_mutex_lock(&time_mutex, K_FOREVER);
	int64_t ep_ms = current_epoch_ms_locked();

	(void)k_mutex_unlock(&time_mutex);
	return ep_ms;
}

int64_t time_mgr_get_utc_epoch_us(void)
{
	(void)k_mutex_lock(&time_mutex, K_FOREVER);
	int64_t ep_us = current_epoch_us_locked();

	(void)k_mutex_unlock(&time_mutex);
	return ep_us;
}

int64_t time_mgr_epoch_us_at_uptime_us(int64_t target_uptime_us)
{
	(void)k_mutex_lock(&time_mutex, K_FOREVER);
	int64_t ep_us = base_epoch_us + (target_uptime_us - base_uptime_us);

	(void)k_mutex_unlock(&time_mutex);
	return ep_us;
}

int time_mgr_set_unix_us(int64_t unix_us, enum watch_time_source src)
{
	if (unix_us < 1700000000000000LL) {
		return -EINVAL;
	}

	uint32_t unix_ts = (uint32_t)(unix_us / 1000000LL);

	(void)k_mutex_lock(&time_mutex, K_FOREVER);
	uint32_t prev_ts = (cur_time_src == WATCH_TIME_SRC_UNSET)
				   ? 0U
				   : (uint32_t)(current_epoch_us_locked() / 1000000LL);

	base_uptime_us = now_uptime_us();
	base_epoch_us = unix_us;
	cur_time_src = src;
	schedule_next_minute_locked();
	(void)k_mutex_unlock(&time_mutex);

	save_epoch_setting((int64_t)unix_ts);
	int64_t diff_s = (int64_t)unix_ts - (int64_t)prev_ts;

	if (diff_s < 0) {
		diff_s = -diff_s;
	}
	if (prev_ts == 0U || diff_s >= 2LL) {
		(void)flash_log_append_time_anchor(unix_ts, prev_ts, (uint8_t)src);
	}
	sensor_mgr_notify_date_changed();
	publish_now(true);
	return 0;
}

int time_mgr_set_unix_ms(int64_t unix_ms, enum watch_time_source src)
{
	if (unix_ms < 1700000000000LL) {
		return -EINVAL;
	}
	return time_mgr_set_unix_us(unix_ms * 1000LL, src);
}

int time_mgr_apply_delta_us(int64_t delta_us, enum watch_time_source src)
{
	(void)k_mutex_lock(&time_mutex, K_FOREVER);
	int64_t prev_us = current_epoch_us_locked();
	int64_t new_us = prev_us + delta_us;

	if (new_us < 1700000000000000LL) {
		(void)k_mutex_unlock(&time_mutex);
		return -EINVAL;
	}

	uint32_t prev_ts = (cur_time_src == WATCH_TIME_SRC_UNSET)
				   ? 0U
				   : (uint32_t)(prev_us / 1000000LL);
	uint32_t unix_ts = (uint32_t)(new_us / 1000000LL);

	base_epoch_us += delta_us;
	cur_time_src = src;
	schedule_next_minute_locked();
	(void)k_mutex_unlock(&time_mutex);

	save_epoch_setting((int64_t)unix_ts);
	int64_t diff_s = (int64_t)unix_ts - (int64_t)prev_ts;

	if (diff_s < 0) {
		diff_s = -diff_s;
	}
	if (prev_ts == 0U || diff_s >= 2LL) {
		(void)flash_log_append_time_anchor(unix_ts, prev_ts, (uint8_t)src);
	}
	sensor_mgr_notify_date_changed();
	publish_now(true);
	return 0;
}

int time_mgr_set_unix_sec(uint32_t unix_ts, enum watch_time_source src)
{
	return time_mgr_set_unix_ms((int64_t)unix_ts * 1000LL, src);
}

int16_t time_mgr_get_tz_offset_min(void)
{
	(void)k_mutex_lock(&time_mutex, K_FOREVER);
	int16_t off = local_offset_min_locked();

	(void)k_mutex_unlock(&time_mutex);
	return off;
}

void time_mgr_get_local_time_info(int8_t *tz_15m_out, uint8_t *dst_15m_out)
{
	(void)k_mutex_lock(&time_mutex, K_FOREVER);
	if (tz_15m_out != NULL) {
		*tz_15m_out = cur_tz_15m;
	}
	if (dst_15m_out != NULL) {
		*dst_15m_out = cur_dst_15m;
	}
	(void)k_mutex_unlock(&time_mutex);
}

int time_mgr_set_local_time_info(int8_t tz_15m, uint8_t dst_15m)
{
	bool tz_known = (tz_15m != (int8_t)-128);
	bool dst_known = (dst_15m != 0xFFU);

	if (tz_known && (tz_15m < -48 || tz_15m > 56)) {
		return -EINVAL;
	}
	if (dst_known && (dst_15m != 0U && dst_15m != 2U && dst_15m != 4U && dst_15m != 8U)) {
		return -EINVAL;
	}

	bool changed = false;
	struct persisted_tz_info rec;
	uint32_t utc_ts = 0U;
	enum watch_time_source src = WATCH_TIME_SRC_UNSET;

	(void)k_mutex_lock(&time_mutex, K_FOREVER);
	int8_t new_tz = tz_known ? tz_15m : cur_tz_15m;
	uint8_t new_dst = dst_known ? dst_15m : cur_dst_15m;

	if (new_tz != cur_tz_15m || new_dst != cur_dst_15m) {
		cur_tz_15m = new_tz;
		cur_dst_15m = new_dst;
		changed = true;
	}
	rec.tz_15m = cur_tz_15m;
	rec.dst_15m = cur_dst_15m;
	src = cur_time_src;
	if (src != WATCH_TIME_SRC_UNSET) {
		int64_t ep = current_epoch_ms_locked() / 1000LL;

		utc_ts = (ep > 0LL) ? (uint32_t)ep : 0U;
	}
	(void)k_mutex_unlock(&time_mutex);

	if (changed) {
		if (IS_ENABLED(CONFIG_SETTINGS)) {
			(void)settings_save_one(TZ_SETTINGS_KEY, &rec, sizeof(rec));
		}
		/* Record TZ change in .jsonl without altering monotonic UTC clock */
		(void)flash_log_append_time_anchor(utc_ts, utc_ts, (uint8_t)src);
		sensor_mgr_notify_date_changed();
		publish_now(true);
	}
	return 0;
}

int time_mgr_set_tz_offset_min(int16_t offset_min)
{
	int16_t clamped = CLAMP(offset_min, -720, 840);
	int8_t q15 = (int8_t)(clamped / 15);

	return time_mgr_set_local_time_info(q15, 0U);
}

int time_mgr_set_datetime_ms_src(uint16_t year, uint8_t month, uint8_t mday,
				 uint8_t hour, uint8_t min, uint8_t sec,
				 uint16_t msec, enum watch_time_source src)
{
	if (year < 2020U || year > 2099U || month < 1U || month > 12U ||
	    hour > 23U || min > 59U || sec > 59U || msec > 999U) {
		return -EINVAL;
	}
	uint8_t max_d = days_in_month(year, month);

	if (mday < 1U || mday > max_d) {
		return -EINVAL;
	}

	/* Input is local civil wall-clock time (per BLE CTS 0x2A2B); store strictly UTC */
	int64_t local_s = calendar_to_epoch_sec(year, month, mday, hour, min, sec);
	int64_t utc_s = local_s - (int64_t)time_mgr_get_tz_offset_min() * 60LL;

	if (utc_s < 1700000000LL) {
		return -EINVAL;
	}
	return time_mgr_set_unix_ms(utc_s * 1000LL + (int64_t)msec, src);
}

int time_mgr_set_datetime_src(uint16_t year, uint8_t month, uint8_t mday,
			      uint8_t hour, uint8_t min, uint8_t sec,
			      enum watch_time_source src)
{
	return time_mgr_set_datetime_ms_src(year, month, mday, hour, min, sec, 0U, src);
}

int time_mgr_set_datetime(uint16_t year, uint8_t month, uint8_t mday,
			  uint8_t hour, uint8_t min, uint8_t sec)
{
	return time_mgr_set_datetime_src(year, month, mday, hour, min, sec, WATCH_TIME_SRC_MANUAL);
}

void time_mgr_save_now(void)
{
	(void)k_mutex_lock(&time_mutex, K_FOREVER);
	int64_t ep_s = current_epoch_ms_locked() / 1000LL;

	(void)k_mutex_unlock(&time_mutex);
	save_epoch_setting(ep_s);
}

const char *time_mgr_wday_short(uint8_t wday)
{
	static const char *const names[7] = {
		"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"
	};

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
