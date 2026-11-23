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
	WATCH_LIGHT_LOW  = 0, /* Soft night glow (~15% / 38)     */
	WATCH_LIGHT_MED  = 1, /* Crisp default (~40% / 102)      */
	WATCH_LIGHT_HIGH = 2, /* High brightness (~80% / 204)    */
	WATCH_LIGHT_COUNT = 3,
};

#define WATCH_LED_COLOR_COUNT 12U
#define WATCH_LED_BRI_STEPS   16U

struct watch_led_debug_state {
	uint8_t color_idx;
	uint8_t bri_idx;
	uint8_t bri_pct;
	uint8_t bri_raw;       /* 0..255 scale */
	const char *color_name;
	uint8_t preview_lpm_color;
	uint8_t r0, g0, b0;    /* Actual scaled 0..255 sent to LED2 (bottom) */
	uint8_t r1, g1, b1;    /* Actual scaled 0..255 sent to LED1 (top)    */
	bool continuous_on;
};

enum watch_tune_id {
	WATCH_TUNE_MORNING_MOOD   = 0,
	WATCH_TUNE_SANDSTORM      = 1,
	WATCH_TUNE_IMPERIAL_MARCH = 2,
	WATCH_TUNE_MC_SWEDEN      = 3,
	WATCH_TUNE_MC_WET_HANDS   = 4,
	WATCH_TUNE_MAX_4KHZ_LOUD  = 5,
	WATCH_TUNE_COUNT          = 6,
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
bool feedback_mgr_is_backlight_popup_on(void);

enum watch_light_level feedback_mgr_get_light_level(void);
void feedback_mgr_cycle_light_level(void);
const char *feedback_mgr_light_level_str(enum watch_light_level lvl);

/* Interactive RGB Colour + Brightness Debug Controls */
void feedback_mgr_get_led_debug_state(struct watch_led_debug_state *out);
void feedback_mgr_step_led_color(int delta);
void feedback_mgr_step_led_brightness(int delta);
void feedback_mgr_set_led_continuous(bool enable);
uint8_t feedback_mgr_color_preset_lpm(uint8_t color_idx);

/* Interactive Buzzer Frequency Tuner Debug Controls (1000..8000 Hz in 25 Hz steps) */
#define WATCH_BUZZER_MIN_HZ  1000U
#define WATCH_BUZZER_MAX_HZ  8000U
#define WATCH_BUZZER_STEP_HZ   25U

struct watch_buzzer_debug_state {
	bool active;
	uint16_t freq_hz;
	uint16_t min_freq_hz;
	uint16_t max_freq_hz;
	uint16_t step_hz;
};

void feedback_mgr_get_buzzer_debug_state(struct watch_buzzer_debug_state *out);
void feedback_mgr_toggle_buzzer_debug(void);
void feedback_mgr_step_buzzer_freq(int delta_steps);
void feedback_mgr_stop_buzzer_debug(void);

/* Buzzer chimes & multi-track tune player */
bool feedback_mgr_get_sound_enabled(void);
void feedback_mgr_toggle_sound(void);
void feedback_mgr_set_quiet_hours(bool enabled, uint16_t start_min, uint16_t end_min);
void feedback_mgr_get_quiet_hours(bool *enabled_out, uint16_t *start_min_out,
				  uint16_t *end_min_out);
bool feedback_mgr_is_quiet_hours_active(void);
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
void feedback_mgr_start_urgent_notif(void);
void feedback_mgr_stop_find_my_watch(void);
bool feedback_mgr_is_finding_watch(void);

#endif /* SMARTWATCH_MANAGERS_FEEDBACK_MGR_H_ */
