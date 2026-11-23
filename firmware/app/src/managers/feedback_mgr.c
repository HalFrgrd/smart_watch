/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Haptic/Audio Chime, 5-Second Cutout Backlight & Adaptive VCOM Keepalive Manager
 *
 * Coordinates:
 *   1. Cutout WS2812B LED2 -> LED1 RGB backlight (LDO2 = 0V idle).
 *   2. JDI LPM013M126A serial M1 VCOM keepalive:
 *        - 1 Hz (1000 ms, 8 us SPI) normally for ultra-low-power reflective contrast.
 *        - 50 Hz (20 ms) automatically while the 5-second transmissive backlight is ON.
 *   3. U7 CMT-4023S-SMT-TR magnetic buzzer PWM chimes on P1.09 / PWM20.
 */

#include "managers/feedback_mgr.h"
#include "managers/time_mgr.h"
#include "managers/watch_tunes.h"
#include "events/watch_events.h"
#include "hal/lpm013m126a.h"
#include "hal/ws2812_nrf54.h"

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/pwm.h>
#include <zephyr/settings/settings.h>
#include <zephyr/sys/util.h>
#include <zephyr/zbus/zbus.h>

#define SOUND_SETTINGS_KEY "sw/sound_en"
#define LIGHT_SETTINGS_KEY "sw/light_lvl"
#define LED_COLOR_KEY      "sw/led_col"
#define LED_BRI_KEY        "sw/led_bri"
#define QUIET_HOURS_KEY    "sw/quiet_hrs"

struct persisted_quiet_hours {
	uint8_t enabled;
	uint8_t reserved;
	uint16_t start_min; /* 0..1439 */
	uint16_t end_min;   /* 0..1439 */
};

#define BACKLIGHT_DURATION_MS   5000U
#define VCOM_IDLE_PERIOD_MS     1000U
#define VCOM_BACKLIGHT_PERIOD_MS  20U

struct led_color_preset {
	const char *name;
	uint8_t lpm_col;
	uint8_t r0, g0, b0;
	uint8_t r1, g1, b1;
};

static const struct led_color_preset led_color_presets[WATCH_LED_COLOR_COUNT] = {
	[0]  = { "PURE WHITE", LPM_WHITE,   255, 255, 255, 255, 255, 255 },
	[1]  = { "WARM WHITE", LPM_YELLOW,  255, 185, 100, 255, 185, 100 },
	[2]  = { "ICE CYAN",   LPM_CYAN,      0, 255, 255,   0, 255, 255 },
	[3]  = { "RED",        LPM_RED,     255,   0,   0, 255,   0,   0 },
	[4]  = { "AMBER GOLD", LPM_YELLOW,  255, 130,   0, 255, 130,   0 },
	[5]  = { "YELLOW",     LPM_YELLOW,  255, 230,   0, 255, 230,   0 },
	[6]  = { "EMERALD",    LPM_GREEN,     0, 255,   0,   0, 255,   0 },
	[7]  = { "MINT",       LPM_GREEN,    50, 255, 140,  50, 255, 140 },
	[8]  = { "DEEP BLUE",  LPM_BLUE,      0,  40, 255,   0,  40, 255 },
	[9]  = { "PURPLE",     LPM_MAGENTA, 155,   0, 255, 155,   0, 255 },
	[10] = { "MAGENTA",    LPM_MAGENTA, 255,   0, 170, 255,   0, 170 },
	[11] = { "DUAL R+C",   LPM_RED,     255,   0,   0,   0, 255, 255 },
};

struct led_bri_step {
	uint8_t pct;
	uint8_t raw; /* 0..255 */
};

static const struct led_bri_step led_bri_steps[WATCH_LED_BRI_STEPS] = {
	[0]  = {   0U,   0U },
	[1]  = {   2U,   5U },
	[2]  = {   5U,  13U },
	[3]  = {   8U,  20U },
	[4]  = {  12U,  31U },
	[5]  = {  16U,  41U },
	[6]  = {  20U,  51U },
	[7]  = {  25U,  64U },
	[8]  = {  30U,  77U },
	[9]  = {  40U, 102U },
	[10] = {  50U, 128U },
	[11] = {  60U, 153U },
	[12] = {  70U, 179U },
	[13] = {  80U, 204U },
	[14] = {  90U, 230U },
	[15] = { 100U, 255U },
};

static const struct pwm_dt_spec buzzer_pwm = PWM_DT_SPEC_GET(DT_NODELABEL(buzzer_pwm));

static volatile bool backlight_active;
static bool led_continuous_mode;
static bool sound_enabled = true;
static bool quiet_hours_enabled;
static uint16_t quiet_start_min = 22U * 60U; /* 22:00 */
static uint16_t quiet_end_min = 7U * 60U;    /* 07:00 */
static enum watch_light_level light_level = WATCH_LIGHT_MED;
static uint8_t led_color_idx;
static uint8_t led_bri_idx = 9U; /* Default: 40% (102/255) */

static void backlight_off_work_fn(struct k_work *work);
static void vcom_keepalive_work_fn(struct k_work *work);
static void find_backlight_work_fn(struct k_work *work);
static void buzzer_off_timer_fn(struct k_timer *timer);
static void melody_step_timer_fn(struct k_timer *timer);

static K_WORK_DELAYABLE_DEFINE(backlight_off_work, backlight_off_work_fn);
static K_WORK_DELAYABLE_DEFINE(vcom_keepalive_work, vcom_keepalive_work_fn);
static K_WORK_DEFINE(find_backlight_work, find_backlight_work_fn);
static K_TIMER_DEFINE(buzzer_off_timer, buzzer_off_timer_fn, NULL);
static K_TIMER_DEFINE(melody_step_timer, melody_step_timer_fn, NULL);

static enum watch_tune_id active_tune_id = WATCH_TUNE_MORNING_MOOD;
static size_t melody_idx;
static bool melody_in_gap;
static bool melody_playing;
static bool melody_paused;
static bool melody_force_play;
static bool melody_find_mode;

static void compute_scaled_led_rgb(uint8_t *r0, uint8_t *g0, uint8_t *b0,
				   uint8_t *r1, uint8_t *g1, uint8_t *b1)
{
	const struct led_color_preset *cp =
		&led_color_presets[led_color_idx % WATCH_LED_COLOR_COUNT];
	uint32_t scale = led_bri_steps[led_bri_idx % WATCH_LED_BRI_STEPS].raw;

	*r0 = (uint8_t)(((uint32_t)cp->r0 * scale + 127U) / 255U);
	*g0 = (uint8_t)(((uint32_t)cp->g0 * scale + 127U) / 255U);
	*b0 = (uint8_t)(((uint32_t)cp->b0 * scale + 127U) / 255U);
	*r1 = (uint8_t)(((uint32_t)cp->r1 * scale + 127U) / 255U);
	*g1 = (uint8_t)(((uint32_t)cp->g1 * scale + 127U) / 255U);
	*b1 = (uint8_t)(((uint32_t)cp->b1 * scale + 127U) / 255U);
}

static void apply_live_led_output(void)
{
	uint8_t r0, g0, b0, r1, g1, b1;

	compute_scaled_led_rgb(&r0, &g0, &b0, &r1, &g1, &b1);
	if (r0 == 0U && g0 == 0U && b0 == 0U && r1 == 0U && g1 == 0U && b1 == 0U) {
		backlight_active = false;
		(void)ws2812_rev13_power_off();
		(void)k_work_reschedule(&vcom_keepalive_work, K_MSEC(VCOM_IDLE_PERIOD_MS));
		return;
	}
	if (ws2812_rev13_set_both(r0, g0, b0, r1, g1, b1) == 0) {
		backlight_active = true;
		(void)k_work_reschedule(&vcom_keepalive_work, K_MSEC(VCOM_BACKLIGHT_PERIOD_MS));
	}
}

static void backlight_off_work_fn(struct k_work *work)
{
	ARG_UNUSED(work);
	if (led_continuous_mode) {
		return;
	}
	backlight_active = false;
	(void)ws2812_rev13_power_off();
	(void)k_work_reschedule(&vcom_keepalive_work, K_MSEC(VCOM_IDLE_PERIOD_MS));
	(void)zbus_chan_notify(&chan_time, K_NO_WAIT);
}

static void vcom_keepalive_work_fn(struct k_work *work)
{
	ARG_UNUSED(work);
	(void)lpm013m126a_toggle_vcom();

	uint32_t next_ms = backlight_active ? VCOM_BACKLIGHT_PERIOD_MS : VCOM_IDLE_PERIOD_MS;

	(void)k_work_reschedule(&vcom_keepalive_work, K_MSEC(next_ms));
}

static void find_backlight_work_fn(struct k_work *work)
{
	ARG_UNUSED(work);
	feedback_mgr_trigger_backlight_5s();
}

static void buzzer_off_timer_fn(struct k_timer *timer)
{
	ARG_UNUSED(timer);
	if (pwm_is_ready_dt(&buzzer_pwm)) {
		(void)pwm_set_dt(&buzzer_pwm, PWM_USEC(250), 0U);
	}
}

static void melody_step_timer_fn(struct k_timer *timer)
{
	ARG_UNUSED(timer);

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
				/* Loop continuously; only re-trigger backlight in Find My Watch */
				melody_idx = 0U;
				if (melody_force_play) {
					(void)k_work_submit(&find_backlight_work);
				}
				k_timer_start(&melody_step_timer, K_MSEC(120U), K_NO_WAIT);
				return;
			}
			melody_playing = false;
			melody_paused = false;
			return;
		}
		k_timer_start(&melody_step_timer, K_MSEC(gap_ms), K_NO_WAIT);
		return;
	}

	if (melody_idx >= t->note_count) {
		feedback_mgr_stop_melody();
		return;
	}

	const struct melody_note *n = &t->notes[melody_idx];

	if (n->freq_hz > 0U) {
		uint32_t period_us = 1000000U / (uint32_t)n->freq_hz;
		uint32_t div = (melody_find_mode || t->duty_div == 0U) ? 2U : (uint32_t)t->duty_div;
		uint32_t pulse_us = period_us / div;

		(void)pwm_set_dt(&buzzer_pwm, PWM_USEC(period_us), PWM_USEC(pulse_us));
	} else {
		(void)pwm_set_dt(&buzzer_pwm, PWM_USEC(250), 0U);
	}

	uint32_t tone_ms = (n->dur_ms > gap_ms) ? (n->dur_ms - gap_ms) : n->dur_ms;

	melody_in_gap = true;
	k_timer_start(&melody_step_timer, K_MSEC(tone_ms), K_NO_WAIT);
}

static void play_tone_async(uint32_t period_usec, uint32_t pulse_usec, uint32_t duration_ms)
{
	if (!sound_enabled || melody_playing || !pwm_is_ready_dt(&buzzer_pwm)) {
		return;
	}
	if (pwm_set_dt(&buzzer_pwm, PWM_USEC(period_usec), PWM_USEC(pulse_usec)) == 0) {
		k_timer_start(&buzzer_off_timer, K_MSEC(duration_ms), K_NO_WAIT);
	}
}

int feedback_mgr_init(void)
{
	if (pwm_is_ready_dt(&buzzer_pwm)) {
		(void)pwm_set_dt(&buzzer_pwm, PWM_USEC(250), 0U);
	}

	int ret = ws2812_rev13_init();

	sound_enabled = true;

	if (IS_ENABLED(CONFIG_SETTINGS)) {
		uint8_t l_lvl = (uint8_t)WATCH_LIGHT_MED;
		uint8_t c_idx = 0U;
		uint8_t b_idx = 9U;

		if (settings_load_one(LIGHT_SETTINGS_KEY, &l_lvl, sizeof(l_lvl)) ==
		    (ssize_t)sizeof(l_lvl) && l_lvl < (uint8_t)WATCH_LIGHT_COUNT) {
			light_level = (enum watch_light_level)l_lvl;
		}
		if (settings_load_one(LED_COLOR_KEY, &c_idx, sizeof(c_idx)) ==
		    (ssize_t)sizeof(c_idx) && c_idx < WATCH_LED_COLOR_COUNT) {
			led_color_idx = c_idx;
		}
		if (settings_load_one(LED_BRI_KEY, &b_idx, sizeof(b_idx)) ==
		    (ssize_t)sizeof(b_idx) && b_idx < WATCH_LED_BRI_STEPS) {
			led_bri_idx = b_idx;
		}
		struct persisted_quiet_hours qh = { 0 };

		if (settings_load_one(QUIET_HOURS_KEY, &qh, sizeof(qh)) == (ssize_t)sizeof(qh) &&
		    qh.start_min < 1440U && qh.end_min < 1440U) {
			quiet_hours_enabled = (qh.enabled != 0U);
			quiet_start_min = qh.start_min;
			quiet_end_min = qh.end_min;
		}
	}

	backlight_active = false;
	(void)k_work_reschedule(&vcom_keepalive_work, K_MSEC(VCOM_IDLE_PERIOD_MS));
	return ret;
}

void feedback_mgr_trigger_backlight_5s(void)
{
	if (led_bri_idx == 0U) {
		led_bri_idx = 9U; /* Ensure 5s backlight hold turns on at >= 40% if set to 0% */
	}
	apply_live_led_output();
	if (!led_continuous_mode) {
		(void)k_work_reschedule(&backlight_off_work, K_MSEC(BACKLIGHT_DURATION_MS));
		(void)zbus_chan_notify(&chan_time, K_NO_WAIT);
	}
}

void feedback_mgr_backlight_off(void)
{
	if (led_continuous_mode) {
		return;
	}
	(void)k_work_cancel_delayable(&backlight_off_work);
	backlight_active = false;
	(void)ws2812_rev13_power_off();
	(void)k_work_reschedule(&vcom_keepalive_work, K_MSEC(VCOM_IDLE_PERIOD_MS));
	(void)zbus_chan_notify(&chan_time, K_NO_WAIT);
}

bool feedback_mgr_is_backlight_on(void)
{
	return backlight_active;
}

bool feedback_mgr_is_backlight_popup_on(void)
{
	return backlight_active && !led_continuous_mode;
}

enum watch_light_level feedback_mgr_get_light_level(void)
{
	return light_level;
}

void feedback_mgr_cycle_light_level(void)
{
	light_level = (enum watch_light_level)(((unsigned int)light_level + 1U) %
					       (unsigned int)WATCH_LIGHT_COUNT);
	/* Map LOW / MED / HIGH setting pill to 16% / 40% / 80% brightness */
	if (light_level == WATCH_LIGHT_LOW) {
		led_bri_idx = 5U; /* 16% (41/255) */
	} else if (light_level == WATCH_LIGHT_MED) {
		led_bri_idx = 9U; /* 40% (102/255) */
	} else {
		led_bri_idx = 13U; /* 80% (204/255) */
	}
	if (IS_ENABLED(CONFIG_SETTINGS)) {
		uint8_t v = (uint8_t)light_level;

		(void)settings_save_one(LIGHT_SETTINGS_KEY, &v, sizeof(v));
		(void)settings_save_one(LED_BRI_KEY, &led_bri_idx, sizeof(led_bri_idx));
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

uint8_t feedback_mgr_color_preset_lpm(uint8_t color_idx)
{
	return led_color_presets[color_idx % WATCH_LED_COLOR_COUNT].lpm_col;
}

void feedback_mgr_get_led_debug_state(struct watch_led_debug_state *out)
{
	if (out == NULL) {
		return;
	}
	const struct led_color_preset *cp =
		&led_color_presets[led_color_idx % WATCH_LED_COLOR_COUNT];
	const struct led_bri_step *bs =
		&led_bri_steps[led_bri_idx % WATCH_LED_BRI_STEPS];

	out->color_idx = led_color_idx;
	out->bri_idx = led_bri_idx;
	out->bri_pct = bs->pct;
	out->bri_raw = bs->raw;
	out->color_name = cp->name;
	out->preview_lpm_color = cp->lpm_col;
	compute_scaled_led_rgb(&out->r0, &out->g0, &out->b0,
			       &out->r1, &out->g1, &out->b1);
	out->continuous_on = led_continuous_mode && (bs->raw > 0U);
}

void feedback_mgr_step_led_color(int delta)
{
	int count = (int)WATCH_LED_COLOR_COUNT;
	int next = ((int)led_color_idx + delta) % count;

	if (next < 0) {
		next += count;
	}
	led_color_idx = (uint8_t)next;
	if (IS_ENABLED(CONFIG_SETTINGS)) {
		(void)settings_save_one(LED_COLOR_KEY, &led_color_idx, sizeof(led_color_idx));
	}
	if (led_continuous_mode || backlight_active) {
		apply_live_led_output();
	}
}

void feedback_mgr_step_led_brightness(int delta)
{
	int count = (int)WATCH_LED_BRI_STEPS;
	int next = ((int)led_bri_idx + delta) % count;

	if (next < 0) {
		next += count;
	}
	led_bri_idx = (uint8_t)next;
	if (IS_ENABLED(CONFIG_SETTINGS)) {
		(void)settings_save_one(LED_BRI_KEY, &led_bri_idx, sizeof(led_bri_idx));
	}
	if (led_continuous_mode || backlight_active) {
		apply_live_led_output();
	}
}

void feedback_mgr_set_led_continuous(bool enable)
{
	led_continuous_mode = enable;
	if (enable) {
		(void)k_work_cancel_delayable(&backlight_off_work);
		apply_live_led_output();
	} else {
		feedback_mgr_backlight_off();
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

void feedback_mgr_set_quiet_hours(bool enabled, uint16_t start_min, uint16_t end_min)
{
	if (start_min >= 1440U) {
		start_min %= 1440U;
	}
	if (end_min >= 1440U) {
		end_min %= 1440U;
	}
	quiet_hours_enabled = enabled;
	quiet_start_min = start_min;
	quiet_end_min = end_min;

	if (IS_ENABLED(CONFIG_SETTINGS)) {
		struct persisted_quiet_hours qh = {
			.enabled = enabled ? 1U : 0U,
			.reserved = 0U,
			.start_min = start_min,
			.end_min = end_min,
		};

		(void)settings_save_one(QUIET_HOURS_KEY, &qh, sizeof(qh));
	}
}

void feedback_mgr_get_quiet_hours(bool *enabled_out, uint16_t *start_min_out,
				  uint16_t *end_min_out)
{
	if (enabled_out != NULL) {
		*enabled_out = quiet_hours_enabled;
	}
	if (start_min_out != NULL) {
		*start_min_out = quiet_start_min;
	}
	if (end_min_out != NULL) {
		*end_min_out = quiet_end_min;
	}
}

bool feedback_mgr_is_quiet_hours_active(void)
{
	if (!quiet_hours_enabled || quiet_start_min == quiet_end_min) {
		return false;
	}

	struct watch_time_msg tm;

	time_mgr_get_now(&tm);
	uint16_t now_min = (uint16_t)tm.hour * 60U + (uint16_t)tm.min;

	if (quiet_start_min < quiet_end_min) {
		return (now_min >= quiet_start_min) && (now_min < quiet_end_min);
	}
	/* Window crosses midnight (e.g. 22:00 -> 07:00) */
	return (now_min >= quiet_start_min) || (now_min < quiet_end_min);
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
	k_timer_stop(&buzzer_off_timer);
	active_tune_id = WATCH_TUNE_MORNING_MOOD;
	melody_idx = 0U;
	melody_in_gap = false;
	melody_paused = false;
	melody_playing = true;
	melody_step_timer_fn(&melody_step_timer);
}

void feedback_mgr_play_tune(enum watch_tune_id tune)
{
	if ((unsigned int)tune >= (unsigned int)WATCH_TUNE_COUNT ||
	    !pwm_is_ready_dt(&buzzer_pwm)) {
		return;
	}
	melody_find_mode = false;
	melody_force_play = true;
	k_timer_stop(&buzzer_off_timer);
	active_tune_id = tune;
	melody_idx = 0U;
	melody_in_gap = false;
	melody_paused = false;
	melody_playing = true;
	melody_step_timer_fn(&melody_step_timer);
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
		k_timer_stop(&melody_step_timer);
		(void)pwm_set_dt(&buzzer_pwm, PWM_USEC(250), 0U);
		return;
	}

	/* Same tune currently paused -> Resume from paused note */
	if (melody_playing && melody_paused && active_tune_id == tune) {
		melody_paused = false;
		melody_in_gap = false;
		melody_force_play = true;
		melody_step_timer_fn(&melody_step_timer);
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
	bool was_playing = melody_playing;

	melody_playing = false;
	melody_paused = false;
	melody_in_gap = false;
	melody_force_play = false;
	melody_find_mode = false;
	k_timer_stop(&melody_step_timer);
	if (was_playing && pwm_is_ready_dt(&buzzer_pwm)) {
		(void)pwm_set_dt(&buzzer_pwm, PWM_USEC(250), 0U);
	}
}

void feedback_mgr_start_find_my_watch(enum watch_tune_id tune)
{
	if ((unsigned int)tune >= (unsigned int)WATCH_TUNE_COUNT) {
		tune = WATCH_TUNE_MAX_4KHZ_LOUD;
	}
	if (!pwm_is_ready_dt(&buzzer_pwm)) {
		return;
	}
	k_timer_stop(&buzzer_off_timer);
	active_tune_id = tune;
	melody_idx = 0U;
	melody_in_gap = false;
	melody_paused = false;
	melody_force_play = true;
	melody_find_mode = true;
	melody_playing = true;
	feedback_mgr_trigger_backlight_5s();
	melody_step_timer_fn(&melody_step_timer);
}

void feedback_mgr_start_urgent_notif(void)
{
	if (!sound_enabled || !pwm_is_ready_dt(&buzzer_pwm)) {
		return;
	}
	k_timer_stop(&buzzer_off_timer);
	active_tune_id = WATCH_TUNE_MAX_4KHZ_LOUD;
	melody_idx = 0U;
	melody_in_gap = false;
	melody_paused = false;
	melody_force_play = false; /* Respects sound_enabled (mute) setting; no backlight */
	melody_find_mode = true;
	melody_playing = true;
	melody_step_timer_fn(&melody_step_timer);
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

/* =========================================================================
 * Interactive Buzzer Frequency Tuner (1000..8000 Hz in 25 Hz steps, 50% duty)
 * ========================================================================= */
static bool buzzer_dbg_active;
static uint16_t buzzer_dbg_freq_hz = 4000U;

static void apply_buzzer_dbg_pwm(void)
{
	if (!pwm_is_ready_dt(&buzzer_pwm)) {
		return;
	}
	if (!buzzer_dbg_active || buzzer_dbg_freq_hz == 0U) {
		(void)pwm_set_dt(&buzzer_pwm, PWM_USEC(250), 0U);
		return;
	}
	uint32_t period_us = 1000000U / (uint32_t)buzzer_dbg_freq_hz;
	uint32_t pulse_us = period_us / 2U; /* 50% duty cycle square wave */

	(void)pwm_set_dt(&buzzer_pwm, PWM_USEC(period_us), PWM_USEC(pulse_us));
}

void feedback_mgr_get_buzzer_debug_state(struct watch_buzzer_debug_state *out)
{
	if (out == NULL) {
		return;
	}
	out->active = buzzer_dbg_active;
	out->freq_hz = buzzer_dbg_freq_hz;
	out->min_freq_hz = WATCH_BUZZER_MIN_HZ;
	out->max_freq_hz = WATCH_BUZZER_MAX_HZ;
	out->step_hz = WATCH_BUZZER_STEP_HZ;
}

void feedback_mgr_toggle_buzzer_debug(void)
{
	if (!pwm_is_ready_dt(&buzzer_pwm)) {
		return;
	}
	feedback_mgr_stop_melody();
	k_timer_stop(&buzzer_off_timer);

	buzzer_dbg_active = !buzzer_dbg_active;
	apply_buzzer_dbg_pwm();
}

void feedback_mgr_step_buzzer_freq(int delta_steps)
{
	int32_t next = (int32_t)buzzer_dbg_freq_hz +
		       (int32_t)delta_steps * (int32_t)WATCH_BUZZER_STEP_HZ;

	if (next < (int32_t)WATCH_BUZZER_MIN_HZ) {
		next = (int32_t)WATCH_BUZZER_MIN_HZ;
	}
	if (next > (int32_t)WATCH_BUZZER_MAX_HZ) {
		next = (int32_t)WATCH_BUZZER_MAX_HZ;
	}
	buzzer_dbg_freq_hz = (uint16_t)next;
	if (buzzer_dbg_active) {
		apply_buzzer_dbg_pwm();
	}
}

void feedback_mgr_stop_buzzer_debug(void)
{
	if (!buzzer_dbg_active) {
		return;
	}
	buzzer_dbg_active = false;
	apply_buzzer_dbg_pwm();
}
