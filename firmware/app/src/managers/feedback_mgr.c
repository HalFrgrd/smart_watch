/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Haptic/Audio Chime, 5-Second Cutout Backlight & Adaptive VCOM Keepalive Manager
 *
 * Coordinates:
 *   1. Cutout WS2812B LED2 -> LED1 white backlight (clamped <= 20/255, LDO2 = 0V idle).
 *   2. JDI LPM013M126A serial M1 VCOM keepalive:
 *        - 1 Hz (1000 ms, 8 us SPI) normally for ultra-low-power reflective contrast.
 *        - 50 Hz (20 ms) automatically while the 5-second transmissive backlight is ON.
 *   3. U7 CMT-4023S-SMT-TR magnetic buzzer PWM chimes on P1.09 / PWM20.
 */

#include "managers/feedback_mgr.h"
#include "managers/morning_mood_melody.h"
#include "hal/lpm013m126a.h"
#include "hal/ws2812_nrf54.h"

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/pwm.h>
#include <zephyr/settings/settings.h>
#include <zephyr/sys/util.h>

#define SOUND_SETTINGS_KEY "sw/sound_en"
#define LIGHT_SETTINGS_KEY "sw/light_lvl"

#define BACKLIGHT_DURATION_MS   5000U
#define VCOM_IDLE_PERIOD_MS     1000U
#define VCOM_BACKLIGHT_PERIOD_MS  20U

static const struct pwm_dt_spec buzzer_pwm = PWM_DT_SPEC_GET(DT_NODELABEL(buzzer_pwm));

static volatile bool backlight_active;
static bool sound_enabled = true;
static enum watch_light_level light_level = WATCH_LIGHT_MED;

static void backlight_off_work_fn(struct k_work *work);
static void vcom_keepalive_work_fn(struct k_work *work);
static void buzzer_off_work_fn(struct k_work *work);
static void melody_step_work_fn(struct k_work *work);

static K_WORK_DELAYABLE_DEFINE(backlight_off_work, backlight_off_work_fn);
static K_WORK_DELAYABLE_DEFINE(vcom_keepalive_work, vcom_keepalive_work_fn);
static K_WORK_DELAYABLE_DEFINE(buzzer_off_work, buzzer_off_work_fn);
static K_WORK_DELAYABLE_DEFINE(melody_step_work, melody_step_work_fn);

static enum watch_tune_id active_tune_id = WATCH_TUNE_MORNING_MOOD;
static size_t melody_idx;
static bool melody_in_gap;
static bool melody_playing;
static bool melody_paused;
static bool melody_force_play;
static bool melody_find_mode;

static void level_to_rgb(enum watch_light_level lvl, uint8_t *r, uint8_t *g, uint8_t *b)
{
	switch (lvl) {
	case WATCH_LIGHT_LOW:
		*r = 6U;
		*g = 6U;
		*b = 7U;
		break;
	case WATCH_LIGHT_HIGH:
		*r = 20U;
		*g = 20U;
		*b = 20U;
		break;
	case WATCH_LIGHT_MED:
	default:
		*r = 13U;
		*g = 13U;
		*b = 15U;
		break;
	}
}

static void backlight_off_work_fn(struct k_work *work)
{
	ARG_UNUSED(work);
	backlight_active = false;
	(void)ws2812_rev13_power_off();
	(void)k_work_reschedule(&vcom_keepalive_work, K_MSEC(VCOM_IDLE_PERIOD_MS));
}

static void vcom_keepalive_work_fn(struct k_work *work)
{
	ARG_UNUSED(work);
	(void)lpm013m126a_toggle_vcom();

	uint32_t next_ms = backlight_active ? VCOM_BACKLIGHT_PERIOD_MS : VCOM_IDLE_PERIOD_MS;

	(void)k_work_reschedule(&vcom_keepalive_work, K_MSEC(next_ms));
}

static void buzzer_off_work_fn(struct k_work *work)
{
	ARG_UNUSED(work);
	if (pwm_is_ready_dt(&buzzer_pwm)) {
		(void)pwm_set_dt(&buzzer_pwm, PWM_USEC(250), 0U);
	}
}

static void melody_step_work_fn(struct k_work *work)
{
	ARG_UNUSED(work);

	if (!melody_playing || melody_paused ||
	    (!sound_enabled && !melody_force_play) ||
	    !pwm_is_ready_dt(&buzzer_pwm)) {
		if (!melody_paused) {
			feedback_mgr_stop_melody();
		}
		return;
	}

	const struct watch_tune_def *t = &watch_tunes[active_tune_id];
	uint16_t gap_ms = t->gap_ms;

	if (melody_in_gap) {
		melody_in_gap = false;
		(void)pwm_set_dt(&buzzer_pwm, PWM_USEC(250), 0U);
		melody_idx++;
		if (melody_idx >= t->note_count) {
			if (melody_find_mode) {
				/* Loop continuously and keep backlight glowing while finding watch */
				melody_idx = 0U;
				feedback_mgr_trigger_backlight_5s();
				(void)k_work_reschedule(&melody_step_work, K_MSEC(120U));
				return;
			}
			melody_playing = false;
			melody_paused = false;
			return;
		}
		(void)k_work_reschedule(&melody_step_work, K_MSEC(gap_ms));
		return;
	}

	if (melody_idx >= t->note_count) {
		feedback_mgr_stop_melody();
		return;
	}

	const struct melody_note *n = &t->notes[melody_idx];

	if (n->freq_hz > 0U) {
		uint32_t period_us = 1000000U / (uint32_t)n->freq_hz;
		/* 50% duty cycle for loud "Find My Watch" alarm; 20% for normal tunes */
		uint32_t pulse_us = melody_find_mode ? (period_us / 2U) : (period_us / 5U);

		(void)pwm_set_dt(&buzzer_pwm, PWM_USEC(period_us), PWM_USEC(pulse_us));
	} else {
		(void)pwm_set_dt(&buzzer_pwm, PWM_USEC(250), 0U);
	}

	uint32_t tone_ms = (n->dur_ms > gap_ms) ? (n->dur_ms - gap_ms) : n->dur_ms;

	melody_in_gap = true;
	(void)k_work_reschedule(&melody_step_work, K_MSEC(tone_ms));
}

static void play_tone_async(uint32_t period_usec, uint32_t pulse_usec, uint32_t duration_ms)
{
	if (!sound_enabled || melody_playing || !pwm_is_ready_dt(&buzzer_pwm)) {
		return;
	}
	if (pwm_set_dt(&buzzer_pwm, PWM_USEC(period_usec), PWM_USEC(pulse_usec)) == 0) {
		(void)k_work_reschedule(&buzzer_off_work, K_MSEC(duration_ms));
	}
}

int feedback_mgr_init(void)
{
	if (pwm_is_ready_dt(&buzzer_pwm)) {
		(void)pwm_set_dt(&buzzer_pwm, PWM_USEC(250), 0U);
	}

	int ret = ws2812_rev13_init();

	if (IS_ENABLED(CONFIG_SETTINGS)) {
		uint8_t s_en = 1U;
		uint8_t l_lvl = (uint8_t)WATCH_LIGHT_MED;

		if (settings_load_one(SOUND_SETTINGS_KEY, &s_en, sizeof(s_en)) ==
		    (ssize_t)sizeof(s_en)) {
			sound_enabled = (s_en != 0U);
		}
		if (settings_load_one(LIGHT_SETTINGS_KEY, &l_lvl, sizeof(l_lvl)) ==
		    (ssize_t)sizeof(l_lvl) && l_lvl < (uint8_t)WATCH_LIGHT_COUNT) {
			light_level = (enum watch_light_level)l_lvl;
		}
	}

	backlight_active = false;
	(void)k_work_reschedule(&vcom_keepalive_work, K_MSEC(VCOM_IDLE_PERIOD_MS));
	return ret;
}

void feedback_mgr_trigger_backlight_5s(void)
{
	uint8_t r, g, b;

	level_to_rgb(light_level, &r, &g, &b);
	if (ws2812_rev13_set_both(r, g, b, r, g, b) == 0) {
		backlight_active = true;
		(void)k_work_reschedule(&vcom_keepalive_work, K_MSEC(VCOM_BACKLIGHT_PERIOD_MS));
		(void)k_work_reschedule(&backlight_off_work, K_MSEC(BACKLIGHT_DURATION_MS));
	}
}

void feedback_mgr_backlight_off(void)
{
	(void)k_work_cancel_delayable(&backlight_off_work);
	backlight_active = false;
	(void)ws2812_rev13_power_off();
	(void)k_work_reschedule(&vcom_keepalive_work, K_MSEC(VCOM_IDLE_PERIOD_MS));
}

bool feedback_mgr_is_backlight_on(void)
{
	return backlight_active;
}

enum watch_light_level feedback_mgr_get_light_level(void)
{
	return light_level;
}

void feedback_mgr_cycle_light_level(void)
{
	light_level = (enum watch_light_level)(((unsigned int)light_level + 1U) %
					       (unsigned int)WATCH_LIGHT_COUNT);
	if (IS_ENABLED(CONFIG_SETTINGS)) {
		uint8_t v = (uint8_t)light_level;

		(void)settings_save_one(LIGHT_SETTINGS_KEY, &v, sizeof(v));
	}
	/* Preview the newly chosen brightness for 5 seconds! */
	feedback_mgr_trigger_backlight_5s();
}

const char *feedback_mgr_light_level_str(enum watch_light_level lvl)
{
	switch (lvl) {
	case WATCH_LIGHT_LOW:
		return "LOW";
	case WATCH_LIGHT_HIGH:
		return "HIGH";
	case WATCH_LIGHT_MED:
	default:
		return "MED";
	}
}

bool feedback_mgr_get_sound_enabled(void)
{
	return sound_enabled;
}

void feedback_mgr_toggle_sound(void)
{
	sound_enabled = !sound_enabled;
	if (!sound_enabled) {
		feedback_mgr_stop_melody();
	}
	if (IS_ENABLED(CONFIG_SETTINGS)) {
		uint8_t v = sound_enabled ? 1U : 0U;

		(void)settings_save_one(SOUND_SETTINGS_KEY, &v, sizeof(v));
	}
	if (sound_enabled) {
		feedback_mgr_click();
	}
}

void feedback_mgr_click(void)
{
	/* Crisp, quiet 10 ms 4.0 kHz UI button tick (15% duty cycle) */
	play_tone_async(250U, 38U, 10U);
}

void feedback_mgr_chirp(void)
{
	/* 32 ms 4.0 kHz resonant confirmation chirp (40% duty cycle) */
	play_tone_async(250U, 100U, 32U);
}

void feedback_mgr_play_morning_mood(void)
{
	if (!sound_enabled || !pwm_is_ready_dt(&buzzer_pwm)) {
		return;
	}
	melody_find_mode = false;
	melody_force_play = false;
	(void)k_work_cancel_delayable(&buzzer_off_work);
	active_tune_id = WATCH_TUNE_MORNING_MOOD;
	melody_idx = 0U;
	melody_in_gap = false;
	melody_paused = false;
	melody_playing = true;
	(void)k_work_reschedule(&melody_step_work, K_NO_WAIT);
}

void feedback_mgr_play_tune(enum watch_tune_id tune)
{
	if ((unsigned int)tune >= (unsigned int)WATCH_TUNE_COUNT ||
	    !pwm_is_ready_dt(&buzzer_pwm)) {
		return;
	}
	melody_find_mode = false;
	melody_force_play = true;
	(void)k_work_cancel_delayable(&buzzer_off_work);
	active_tune_id = tune;
	melody_idx = 0U;
	melody_in_gap = false;
	melody_paused = false;
	melody_playing = true;
	(void)k_work_reschedule(&melody_step_work, K_NO_WAIT);
}

void feedback_mgr_toggle_tune_play_pause(enum watch_tune_id tune)
{
	if ((unsigned int)tune >= (unsigned int)WATCH_TUNE_COUNT ||
	    !pwm_is_ready_dt(&buzzer_pwm)) {
		return;
	}

	/* Same tune currently playing -> Pause at current note */
	if (melody_playing && !melody_paused && active_tune_id == tune) {
		melody_paused = true;
		melody_in_gap = false;
		(void)k_work_cancel_delayable(&melody_step_work);
		(void)pwm_set_dt(&buzzer_pwm, PWM_USEC(250), 0U);
		return;
	}

	/* Same tune currently paused -> Resume from paused note */
	if (melody_playing && melody_paused && active_tune_id == tune) {
		melody_paused = false;
		melody_in_gap = false;
		melody_force_play = true;
		(void)k_work_reschedule(&melody_step_work, K_NO_WAIT);
		return;
	}

	/* Different tune or currently stopped -> Start tune from beginning */
	feedback_mgr_play_tune(tune);
}

enum watch_tune_state feedback_mgr_get_tune_state(enum watch_tune_id *active_tune_out,
						  uint8_t *progress_pct_out)
{
	if (active_tune_out != NULL) {
		*active_tune_out = active_tune_id;
	}
	if (!melody_playing) {
		if (progress_pct_out != NULL) {
			*progress_pct_out = 0U;
		}
		return WATCH_TUNE_STATE_STOPPED;
	}
	if (progress_pct_out != NULL) {
		size_t total = watch_tunes[active_tune_id].note_count;
		size_t cur = (melody_idx < total) ? melody_idx : total;

		*progress_pct_out = (total > 0U)
			? (uint8_t)((cur * 100U) / total)
			: 0U;
	}
	return melody_paused ? WATCH_TUNE_STATE_PAUSED : WATCH_TUNE_STATE_PLAYING;
}

const char *feedback_mgr_tune_title(enum watch_tune_id tune)
{
	if ((unsigned int)tune >= (unsigned int)WATCH_TUNE_COUNT) {
		return "---";
	}
	return watch_tunes[tune].title;
}

void feedback_mgr_stop_melody(void)
{
	melody_playing = false;
	melody_paused = false;
	melody_in_gap = false;
	melody_force_play = false;
	melody_find_mode = false;
	(void)k_work_cancel_delayable(&melody_step_work);
	if (pwm_is_ready_dt(&buzzer_pwm)) {
		(void)pwm_set_dt(&buzzer_pwm, PWM_USEC(250), 0U);
	}
}

void feedback_mgr_start_find_my_watch(enum watch_tune_id tune)
{
	if ((unsigned int)tune >= (unsigned int)WATCH_TUNE_COUNT) {
		tune = WATCH_TUNE_SANDSTORM;
	}
	if (!pwm_is_ready_dt(&buzzer_pwm)) {
		return;
	}
	(void)k_work_cancel_delayable(&buzzer_off_work);
	active_tune_id = tune;
	melody_idx = 0U;
	melody_in_gap = false;
	melody_paused = false;
	melody_force_play = true;
	melody_find_mode = true;
	melody_playing = true;
	feedback_mgr_trigger_backlight_5s();
	(void)k_work_reschedule(&melody_step_work, K_NO_WAIT);
}

void feedback_mgr_stop_find_my_watch(void)
{
	feedback_mgr_stop_melody();
	feedback_mgr_backlight_off();
}

bool feedback_mgr_is_finding_watch(void)
{
	return melody_playing && melody_find_mode;
}
