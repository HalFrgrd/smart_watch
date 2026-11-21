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

/*
 * Edvard Grieg — "Morning Mood" (Peer Gynt, Op. 46 No. 1), opening 8 bars in E Major (6/8)
 * Pitched in octaves 6–7 (1319–2637 Hz) for crisp acoustic output on CMT-4023S-SMT-TR.
 * 48 eighth-note beats @ 210 ms/beat = ~10.1 seconds total.
 */
struct melody_note {
	uint16_t freq_hz; /* 0 = rest */
	uint16_t dur_ms;
};

#define NOTE_E6   1319U
#define NOTE_FS6  1480U
#define NOTE_GS6  1661U
#define NOTE_A6   1760U
#define NOTE_B6   1976U
#define NOTE_CS7  2217U
#define NOTE_DS7  2489U
#define NOTE_E7   2637U

#define BEAT_8TH  210U
#define BEAT_16TH 105U
#define BEAT_DQ   630U /* Dotted quarter (3 eighths) */
#define NOTE_GAP_MS 22U

static const struct melody_note morning_mood_notes[] = {
	/* Bar 1: B - G# - F# - E - F# - G# */
	{ NOTE_B6,  BEAT_8TH }, { NOTE_GS6, BEAT_8TH }, { NOTE_FS6, BEAT_8TH },
	{ NOTE_E6,  BEAT_8TH }, { NOTE_FS6, BEAT_8TH }, { NOTE_GS6, BEAT_8TH },
	/* Bar 2: B - G# - F# - E - (F#-G#-F#-G#) */
	{ NOTE_B6,  BEAT_8TH }, { NOTE_GS6, BEAT_8TH }, { NOTE_FS6, BEAT_8TH },
	{ NOTE_E6,  BEAT_8TH }, { NOTE_FS6, BEAT_16TH }, { NOTE_GS6, BEAT_16TH },
	{ NOTE_FS6, BEAT_16TH }, { NOTE_GS6, BEAT_16TH },
	/* Bar 3: B - G# - B - C# - G# - C# */
	{ NOTE_B6,  BEAT_8TH }, { NOTE_GS6, BEAT_8TH }, { NOTE_B6,  BEAT_8TH },
	{ NOTE_CS7, BEAT_8TH }, { NOTE_GS6, BEAT_8TH }, { NOTE_CS7, BEAT_8TH },
	/* Bar 4: B - G# - F# - E (dotted quarter) */
	{ NOTE_B6,  BEAT_8TH }, { NOTE_GS6, BEAT_8TH }, { NOTE_FS6, BEAT_8TH },
	{ NOTE_E6,  BEAT_DQ  },
	/* Bar 5: D# - B - A - G# - A - B */
	{ NOTE_DS7, BEAT_8TH }, { NOTE_B6,  BEAT_8TH }, { NOTE_A6,  BEAT_8TH },
	{ NOTE_GS6, BEAT_8TH }, { NOTE_A6,  BEAT_8TH }, { NOTE_B6,  BEAT_8TH },
	/* Bar 6: D# - B - A - G# - A - B */
	{ NOTE_DS7, BEAT_8TH }, { NOTE_B6,  BEAT_8TH }, { NOTE_A6,  BEAT_8TH },
	{ NOTE_GS6, BEAT_8TH }, { NOTE_A6,  BEAT_8TH }, { NOTE_B6,  BEAT_8TH },
	/* Bar 7: D# - B - D# - E - B - E */
	{ NOTE_DS7, BEAT_8TH }, { NOTE_B6,  BEAT_8TH }, { NOTE_DS7, BEAT_8TH },
	{ NOTE_E7,  BEAT_8TH }, { NOTE_B6,  BEAT_8TH }, { NOTE_E7,  BEAT_8TH },
	/* Bar 8: D# - B - A - G# (dotted quarter resolve) */
	{ NOTE_DS7, BEAT_8TH }, { NOTE_B6,  BEAT_8TH }, { NOTE_A6,  BEAT_8TH },
	{ NOTE_GS6, BEAT_DQ  },
};

static size_t melody_idx;
static bool melody_in_gap;
static bool melody_playing;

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

	if (!melody_playing || !sound_enabled || !pwm_is_ready_dt(&buzzer_pwm)) {
		feedback_mgr_stop_melody();
		return;
	}

	if (melody_in_gap) {
		melody_in_gap = false;
		(void)pwm_set_dt(&buzzer_pwm, PWM_USEC(250), 0U);
		melody_idx++;
		if (melody_idx >= ARRAY_SIZE(morning_mood_notes)) {
			melody_playing = false;
			return;
		}
		(void)k_work_reschedule(&melody_step_work, K_MSEC(NOTE_GAP_MS));
		return;
	}

	if (melody_idx >= ARRAY_SIZE(morning_mood_notes)) {
		feedback_mgr_stop_melody();
		return;
	}

	const struct melody_note *n = &morning_mood_notes[melody_idx];

	if (n->freq_hz > 0U) {
		uint32_t period_us = 1000000U / (uint32_t)n->freq_hz;
		uint32_t pulse_us = period_us / 5U; /* Gentle 20% musical duty cycle */

		(void)pwm_set_dt(&buzzer_pwm, PWM_USEC(period_us), PWM_USEC(pulse_us));
	} else {
		(void)pwm_set_dt(&buzzer_pwm, PWM_USEC(250), 0U);
	}

	uint32_t tone_ms = (n->dur_ms > NOTE_GAP_MS) ? (n->dur_ms - NOTE_GAP_MS) : n->dur_ms;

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
	(void)k_work_cancel_delayable(&buzzer_off_work);
	melody_idx = 0U;
	melody_in_gap = false;
	melody_playing = true;
	(void)k_work_reschedule(&melody_step_work, K_NO_WAIT);
}

void feedback_mgr_stop_melody(void)
{
	melody_playing = false;
	melody_in_gap = false;
	(void)k_work_cancel_delayable(&melody_step_work);
	if (pwm_is_ready_dt(&buzzer_pwm)) {
		(void)pwm_set_dt(&buzzer_pwm, PWM_USEC(250), 0U);
	}
}
