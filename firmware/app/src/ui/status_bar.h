/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Reusable Top Status Bar (BLE State Pill + USB/Chg Badge + Battery Icon & %)
 */

#ifndef SMARTWATCH_UI_STATUS_BAR_H_
#define SMARTWATCH_UI_STATUS_BAR_H_

#include "events/watch_events.h"

#define UI_STATUS_BAR_HEIGHT 24U

void ui_draw_status_bar(const struct watch_ble_msg *ble,
			const struct watch_power_msg *pwr);

void ui_draw_backlight_time_popup(void);

#endif /* SMARTWATCH_UI_STATUS_BAR_H_ */
