/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Haptic/Audio Chime, 5-Second Cutout Backlight & Adaptive VCOM Keepalive Manager
 */

#ifndef SMARTWATCH_MANAGERS_FEEDBACK_MGR_H_
#define SMARTWATCH_MANAGERS_FEEDBACK_MGR_H_

#include <stdbool.h>
#include <stdint.h>

enum watch_light_level {
	WATCH_LIGHT_LOW  = 0, /* Soft night glow (~1.2 mW)       */
	WATCH_LIGHT_MED  = 1, /* Crisp white default (~2.8 mW)   */
	WATCH_LIGHT_HIGH = 2, /* Max thermal-safe white (< 5 mW) */
	WATCH_LIGHT_COUNT = 3,
};

int feedback_mgr_init(void);

/* 5-second white cutout backlight (SW_2 Top-Left long hold) + 50 Hz VCOM boost */
void feedback_mgr_trigger_backlight_5s(void);
void feedback_mgr_backlight_off(void);
bool feedback_mgr_is_backlight_on(void);

enum watch_light_level feedback_mgr_get_light_level(void);
void feedback_mgr_cycle_light_level(void);
const char *feedback_mgr_light_level_str(enum watch_light_level lvl);

/* Buzzer chimes (respect persistent SOUND ON/OFF setting) */
bool feedback_mgr_get_sound_enabled(void);
void feedback_mgr_toggle_sound(void);
void feedback_mgr_click(void);
void feedback_mgr_chirp(void);
void feedback_mgr_play_morning_mood(void);
void feedback_mgr_stop_melody(void);

#endif /* SMARTWATCH_MANAGERS_FEEDBACK_MGR_H_ */
