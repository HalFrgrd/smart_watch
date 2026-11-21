/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Application Lifecycle & SMF 3-State Power Coordinator (`ui_app` Thread)
 */

#ifndef SMARTWATCH_APP_MGR_APP_MGR_H_
#define SMARTWATCH_APP_MGR_APP_MGR_H_

#include <stddef.h>
#include "events/watch_events.h"

int app_mgr_start(void);

size_t app_mgr_get_app_count(void);
size_t app_mgr_get_active_index(void);
const char *app_mgr_get_active_name(void);
enum watch_power_state app_mgr_get_power_state(void);
const char *app_mgr_power_state_str(enum watch_power_state st);

void app_mgr_request_screen(size_t index);
void app_mgr_cycle_next_screen(void);

#endif /* SMARTWATCH_APP_MGR_APP_MGR_H_ */
