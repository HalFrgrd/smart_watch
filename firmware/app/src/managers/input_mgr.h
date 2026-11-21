/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Physical Pushbutton Manager (SW_1..SW_4 GPIO IRQs, Debounce, Long-Hold & Stuck Guard)
 */

#ifndef SMARTWATCH_MANAGERS_INPUT_MGR_H_
#define SMARTWATCH_MANAGERS_INPUT_MGR_H_

#include <stdint.h>
#include "events/watch_events.h"

int input_mgr_init(void);
uint8_t input_mgr_get_stuck_mask(void);
void input_mgr_inject_event(enum watch_button_id button, enum watch_input_type type);

#endif /* SMARTWATCH_MANAGERS_INPUT_MGR_H_ */
