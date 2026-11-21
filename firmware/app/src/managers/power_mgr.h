/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Power & Fuel Gauge Manager (U8 Nordic nPM1300 + nrf_fuel_gauge EKF)
 */

#ifndef SMARTWATCH_MANAGERS_POWER_MGR_H_
#define SMARTWATCH_MANAGERS_POWER_MGR_H_

#include <stdbool.h>
#include "events/watch_events.h"

int power_mgr_init(void);
void power_mgr_set_power_state(enum watch_power_state state);
void power_mgr_notify_usb_irq(void);
void power_mgr_request_immediate_publish(void);
void power_mgr_get_snapshot(struct watch_power_msg *out);
void power_mgr_checkpoint_state(void);
void power_mgr_enter_ship_mode(void);
void power_mgr_reboot(void);

#endif /* SMARTWATCH_MANAGERS_POWER_MGR_H_ */
