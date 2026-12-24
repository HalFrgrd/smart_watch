/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Wall-Clock Calendar Manager (32.768 kHz LFXO GRTC + RRAM Persistence)
 * Publishes `chan_time` strictly on exact minute boundaries (`1/60 Hz`).
 */

#ifndef SMARTWATCH_MANAGERS_TIME_MGR_H_
#define SMARTWATCH_MANAGERS_TIME_MGR_H_

#include <stdint.h>
#include "events/watch_events.h"

enum watch_time_source {
	WATCH_TIME_SRC_UNSET  = 0,
	WATCH_TIME_SRC_MANUAL = 1,
	WATCH_TIME_SRC_BLE    = 2,
	WATCH_TIME_SRC_RTC    = 3,
};

int time_mgr_init(void);
void time_mgr_get_now(struct watch_time_msg *out);
void time_mgr_get_now_precise(struct watch_time_msg *out, uint8_t *tenth_out);
void time_mgr_utc_sec_to_local(int64_t utc_sec, struct watch_time_msg *out);
void time_mgr_trigger_subsec_10s(void);
void time_mgr_stop_subsec(void);
bool time_mgr_is_subsec_active(void);
enum watch_time_source time_mgr_get_source(void);
uint32_t time_mgr_get_unix_sec(void);
int64_t time_mgr_get_uptime_us(void);
int64_t time_mgr_get_utc_epoch_ms(void);
int64_t time_mgr_get_utc_epoch_us(void);
int64_t time_mgr_epoch_us_at_uptime_us(int64_t target_uptime_us);
int time_mgr_set_unix_us(int64_t unix_us, enum watch_time_source src);
int time_mgr_set_unix_ms(int64_t unix_ms, enum watch_time_source src);
int time_mgr_set_unix_sec(uint32_t unix_ts, enum watch_time_source src);
int time_mgr_apply_delta_us(int64_t delta_us, enum watch_time_source src);
int time_mgr_set_datetime(uint16_t year, uint8_t month, uint8_t mday,
			  uint8_t hour, uint8_t min, uint8_t sec);
int time_mgr_set_datetime_src(uint16_t year, uint8_t month, uint8_t mday,
			      uint8_t hour, uint8_t min, uint8_t sec,
			      enum watch_time_source src);
int time_mgr_set_datetime_ms_src(uint16_t year, uint8_t month, uint8_t mday,
				 uint8_t hour, uint8_t min, uint8_t sec,
				 uint16_t msec, enum watch_time_source src);
void time_mgr_save_now(void);

/* Display/local-midnight timezone offset (internal clock & logs remain strictly UTC) */
int16_t time_mgr_get_tz_offset_min(void);
void time_mgr_get_local_time_info(int8_t *tz_15m_out, uint8_t *dst_15m_out);
int time_mgr_set_local_time_info(int8_t tz_15m, uint8_t dst_15m);
int time_mgr_set_tz_offset_min(int16_t offset_min);

const char *time_mgr_wday_short(uint8_t wday);
const char *time_mgr_month_short(uint8_t month);

#endif /* SMARTWATCH_MANAGERS_TIME_MGR_H_ */
