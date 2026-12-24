/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Sports Workout Screen Applet Helpers
 */

#ifndef SMARTWATCH_WATCH_APPS_SPORTS_APP_H_
#define SMARTWATCH_WATCH_APPS_SPORTS_APP_H_

#include <stdbool.h>

/* True when Sports screen needs 1 Hz redraw for the active workout duration timer */
bool sports_app_needs_1hz_tick(void);

/* True when Sports screen is animating an HR connecting spinner (8 FPS) */
bool sports_app_needs_anim(void);

#endif /* SMARTWATCH_WATCH_APPS_SPORTS_APP_H_ */
