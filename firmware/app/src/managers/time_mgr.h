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

int time_mgr_init(void);
void time_mgr_get_now(struct watch_time_msg *out);
void time_mgr_step_hour(int delta);
void time_mgr_step_minute(int delta);
int time_mgr_set_datetime(uint16_t year, uint8_t month, uint8_t mday,
			  uint8_t hour, uint8_t min, uint8_t sec);
void time_mgr_save_now(void);

const char *time_mgr_wday_short(uint8_t wday);
const char *time_mgr_month_short(uint8_t month);

#endif /* SMARTWATCH_MANAGERS_TIME_MGR_H_ */
