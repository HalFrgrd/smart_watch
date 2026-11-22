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

enum watch_tune_id {
	WATCH_TUNE_MORNING_MOOD   = 0,
	WATCH_TUNE_SANDSTORM      = 1,
	WATCH_TUNE_IMPERIAL_MARCH = 2,
	WATCH_TUNE_MC_SWEDEN      = 3,
	WATCH_TUNE_MC_WET_HANDS   = 4,
	WATCH_TUNE_COUNT          = 5,
};

enum watch_tune_state {
	WATCH_TUNE_STATE_STOPPED = 0,
	WATCH_TUNE_STATE_PLAYING = 1,
	WATCH_TUNE_STATE_PAUSED  = 2,
};

int feedback_mgr_init(void);

/* 5-second white cutout backlight (SW_2 Top-Left long hold) + 50 Hz VCOM boost */
void feedback_mgr_trigger_backlight_5s(void);
void feedback_mgr_backlight_off(void);
bool feedback_mgr_is_backlight_on(void);

enum watch_light_level feedback_mgr_get_light_level(void);
void feedback_mgr_cycle_light_level(void);
const char *feedback_mgr_light_level_str(enum watch_light_level lvl);

/* Buzzer chimes & multi-track tune player */
bool feedback_mgr_get_sound_enabled(void);
void feedback_mgr_toggle_sound(void);
void feedback_mgr_click(void);
void feedback_mgr_chirp(void);
void feedback_mgr_play_morning_mood(void);
void feedback_mgr_play_tune(enum watch_tune_id tune);
void feedback_mgr_toggle_tune_play_pause(enum watch_tune_id tune);
enum watch_tune_state feedback_mgr_get_tune_state(enum watch_tune_id *active_tune_out,
						  uint8_t *progress_pct_out);
const char *feedback_mgr_tune_title(enum watch_tune_id tune);
void feedback_mgr_stop_melody(void);

/* Loud 50%-duty-cycle looping "Find My Watch" alarm + backlight flash */
void feedback_mgr_start_find_my_watch(enum watch_tune_id tune);
void feedback_mgr_stop_find_my_watch(void);
bool feedback_mgr_is_finding_watch(void);

#endif /* SMARTWATCH_MANAGERS_FEEDBACK_MGR_H_ */
