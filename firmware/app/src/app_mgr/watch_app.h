/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Iterable Smartwatch Screen Applet Contract (`STRUCT_SECTION_ITERABLE`)
 */

#ifndef SMARTWATCH_APP_MGR_WATCH_APP_H_
#define SMARTWATCH_APP_MGR_WATCH_APP_H_

#include <stdbool.h>
#include <stdint.h>
#include <zephyr/sys/iterable_sections.h>
#include "events/watch_events.h"
#include "managers/sensor_mgr.h"

enum watch_event_kind {
	WATCH_EVT_TIME   = 0,
	WATCH_EVT_BLE    = 1,
	WATCH_EVT_POWER  = 2,
	WATCH_EVT_SENSOR = 3,
	WATCH_EVT_HR     = 4,
};

struct watch_app_event {
	enum watch_event_kind kind;
	const union watch_zbus_msg_buf *data;
};

struct watch_app_api {
	const char *name;
	uint32_t active_tick_ms;        /* 0 = event-driven only; 16 = 60 FPS continuous */
	uint32_t inactivity_timeout_ms; /* Battery ACTIVE -> WATCHFACE_IDLE timeout      */
	uint32_t sensor_leases;         /* Acquired on_enter and released on_exit        */

	void (*on_enter)(void);
	void (*on_exit)(void);
	/* Returns true if the screen needs a dirty-line redraw */
	bool (*on_event)(const struct watch_app_event *evt);
	/* Returns true if input was consumed (triggers immediate redraw) */
	bool (*on_input)(const struct watch_input_msg *input);
	/* Draws into `lpm013m126a` framebuffer (ui_app thread is sole FB owner) */
	void (*on_render)(enum watch_power_state pwr_state);
};

#define WATCH_APP_DEFINE(_sym, ...) \
	STRUCT_SECTION_ITERABLE(watch_app_api, _sym) = { __VA_ARGS__ }

#endif /* SMARTWATCH_APP_MGR_WATCH_APP_H_ */
