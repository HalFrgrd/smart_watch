/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * SDL2 Pulse-Wave Buzzer Synthesizer for SmartWatch rev13 Desktop Simulator
 * Shares `morning_mood_melody.h` directly with the embedded firmware!
 */

#include "sim_internal.h"
#include "managers/morning_mood_melody.h"

#include <zephyr/kernel.h>
#include <SDL2/SDL.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#define SIM_AUDIO_RATE  44100U
#define SIM_AUDIO_AMP   3800.0f /* Pleasant desktop volume (~12% full scale) */
#define SIM_ENV_SAMPLES 88U     /* ~2 ms anti-pop attack/release ramp */

static SDL_AudioDeviceID audio_dev;

static bool audio_muted = true; /* Muted by default; click bezel speaker icon to unmute */
static int64_t visual_pulse_until_ms;
static enum watch_tune_id active_tune_id = WATCH_TUNE_MORNING_MOOD;
static bool playing_melody;
static bool paused_melody;
static size_t mel_note_idx;
static uint32_t cur_freq_hz;
static uint32_t cur_samples_rem;
static uint32_t cur_samples_total;
static uint32_t cur_gap_samples;
static float cur_duty = 0.20f;
static float osc_phase;

static void load_melody_note_locked(size_t idx)
{
	const struct watch_tune_def *t = &watch_tunes[active_tune_id];

	if (idx >= t->note_count) {
		playing_melody = false;
		paused_melody = false;
		cur_freq_hz = 0U;
		cur_samples_rem = 0U;
		cur_gap_samples = 0U;
		return;
	}
	const struct melody_note *n = &t->notes[idx];
	uint32_t dur_ms = n->dur_ms;
	uint32_t gap_ms = t->gap_ms;
	uint32_t tone_ms = (dur_ms > gap_ms) ? (dur_ms - gap_ms) : dur_ms;

	cur_freq_hz = n->freq_hz;
	cur_samples_total = (tone_ms * SIM_AUDIO_RATE) / 1000U;
	cur_samples_rem = cur_samples_total;
	cur_gap_samples = (gap_ms * SIM_AUDIO_RATE) / 1000U;
	cur_duty = (t->duty_div == 2U) ? 0.50f : 0.20f;
	osc_phase = 0.0f;
}

static void sim_audio_callback(void *userdata, Uint8 *stream, int len)
{
	(void)userdata;
	int16_t *out = (int16_t *)stream;
	int n_samples = len / (int)sizeof(int16_t);

	for (int i = 0; i < n_samples; i++) {
		float sample = 0.0f;

		if (paused_melody) {
			out[i] = 0;
			continue;
		}

		if (cur_samples_rem > 0U) {
			if (cur_freq_hz > 0U) {
				uint32_t pos = cur_samples_total - cur_samples_rem;
				float env = 1.0f;

				if (pos < SIM_ENV_SAMPLES) {
					env = (float)pos / (float)SIM_ENV_SAMPLES;
				} else if (cur_samples_rem < SIM_ENV_SAMPLES) {
					env = (float)cur_samples_rem / (float)SIM_ENV_SAMPLES;
				}

				/* 20% duty pulse wave matching PWM20 watch buzzer timbre */
				float wave = (osc_phase < cur_duty) ? 1.0f : -0.25f;

				sample = wave * env * SIM_AUDIO_AMP;
				osc_phase += (float)cur_freq_hz / (float)SIM_AUDIO_RATE;
				if (osc_phase >= 1.0f) {
					osc_phase -= 1.0f;
				}
			}
			cur_samples_rem--;
		} else if (cur_gap_samples > 0U) {
			cur_gap_samples--;
			if (cur_gap_samples == 0U && playing_melody) {
				mel_note_idx++;
				load_melody_note_locked(mel_note_idx);
			}
		} else if (playing_melody) {
			mel_note_idx++;
			load_melody_note_locked(mel_note_idx);
		}

		out[i] = audio_muted ? 0 : (int16_t)sample;
	}
}

void sim_audio_init(void)
{
	if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
		fprintf(stderr, "[SIM][WARN] SDL audio init skipped: %s\n", SDL_GetError());
		return;
	}

	SDL_AudioSpec want, have;

	memset(&want, 0, sizeof(want));
	want.freq = (int)SIM_AUDIO_RATE;
	want.format = AUDIO_S16SYS;
	want.channels = 1;
	want.samples = 512;
	want.callback = sim_audio_callback;

	audio_dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
	if (audio_dev == 0) {
		fprintf(stderr, "[SIM][WARN] No host audio device: %s\n", SDL_GetError());
		return;
	}
	SDL_PauseAudioDevice(audio_dev, 0);
}

void sim_audio_shutdown(void)
{
	if (audio_dev != 0) {
		SDL_CloseAudioDevice(audio_dev);
		audio_dev = 0;
	}
}

void sim_audio_play_tone(uint16_t freq_hz, uint16_t dur_ms, float duty)
{
	int64_t hold_ms = (dur_ms < 140U) ? 140LL : (int64_t)dur_ms;
	int64_t until = k_uptime_get() + hold_ms;

	if (until > visual_pulse_until_ms) {
		visual_pulse_until_ms = until;
	}
	if (audio_dev == 0) {
		return;
	}
	SDL_LockAudioDevice(audio_dev);
	if (!playing_melody) {
		cur_freq_hz = freq_hz;
		cur_samples_total = ((uint32_t)dur_ms * SIM_AUDIO_RATE) / 1000U;
		cur_samples_rem = cur_samples_total;
		cur_gap_samples = 0U;
		cur_duty = duty;
		osc_phase = 0.0f;
	}
	SDL_UnlockAudioDevice(audio_dev);
}

void sim_audio_play_morning_mood(void)
{
	sim_audio_play_tune(WATCH_TUNE_MORNING_MOOD);
}

void sim_audio_play_tune(enum watch_tune_id tune)
{
	if ((unsigned int)tune >= (unsigned int)WATCH_TUNE_COUNT) {
		return;
	}
	visual_pulse_until_ms = k_uptime_get() + 250LL;
	if (audio_dev != 0) {
		SDL_LockAudioDevice(audio_dev);
	}
	active_tune_id = tune;
	playing_melody = true;
	paused_melody = false;
	mel_note_idx = 0U;
	load_melody_note_locked(0U);
	if (audio_dev != 0) {
		SDL_UnlockAudioDevice(audio_dev);
	}
}

void sim_audio_toggle_tune_play_pause(enum watch_tune_id tune)
{
	if ((unsigned int)tune >= (unsigned int)WATCH_TUNE_COUNT) {
		return;
	}
	if (audio_dev != 0) {
		SDL_LockAudioDevice(audio_dev);
	}
	if (playing_melody && !paused_melody && active_tune_id == tune) {
		paused_melody = true;
		if (audio_dev != 0) {
			SDL_UnlockAudioDevice(audio_dev);
		}
		return;
	}
	if (playing_melody && paused_melody && active_tune_id == tune) {
		paused_melody = false;
		if (audio_dev != 0) {
			SDL_UnlockAudioDevice(audio_dev);
		}
		return;
	}
	if (audio_dev != 0) {
		SDL_UnlockAudioDevice(audio_dev);
	}
	sim_audio_play_tune(tune);
}

enum watch_tune_state sim_audio_get_tune_state(enum watch_tune_id *active_tune_out,
					       uint8_t *progress_pct_out)
{
	if (audio_dev != 0) {
		SDL_LockAudioDevice(audio_dev);
	}
	enum watch_tune_id tid = active_tune_id;
	bool playing = playing_melody;
	bool paused = paused_melody;
	size_t idx = mel_note_idx;
	if (audio_dev != 0) {
		SDL_UnlockAudioDevice(audio_dev);
	}

	if (active_tune_out != NULL) {
		*active_tune_out = tid;
	}
	if (!playing) {
		if (progress_pct_out != NULL) {
			*progress_pct_out = 0U;
		}
		return WATCH_TUNE_STATE_STOPPED;
	}
	if (progress_pct_out != NULL) {
		size_t total = watch_tunes[tid].note_count;
		size_t cur = (idx < total) ? idx : total;

		*progress_pct_out = (total > 0U)
			? (uint8_t)((cur * 100U) / total)
			: 0U;
	}
	return paused ? WATCH_TUNE_STATE_PAUSED : WATCH_TUNE_STATE_PLAYING;
}

void sim_audio_stop(void)
{
	visual_pulse_until_ms = 0;
	if (audio_dev != 0) {
		SDL_LockAudioDevice(audio_dev);
	}
	playing_melody = false;
	paused_melody = false;
	cur_freq_hz = 0U;
	cur_samples_rem = 0U;
	cur_gap_samples = 0U;
	if (audio_dev != 0) {
		SDL_UnlockAudioDevice(audio_dev);
	}
}

void sim_audio_toggle_mute(void)
{
	if (audio_dev != 0) {
		SDL_LockAudioDevice(audio_dev);
		audio_muted = !audio_muted;
		SDL_UnlockAudioDevice(audio_dev);
	} else {
		audio_muted = !audio_muted;
	}
	printf("[SIM] Audio %s\n", audio_muted ? "MUTED" : "UNMUTED");
}

bool sim_audio_is_muted(void)
{
	return audio_muted;
}

bool sim_audio_is_active(void)
{
	bool active = (k_uptime_get() < visual_pulse_until_ms);

	if (audio_dev != 0) {
		SDL_LockAudioDevice(audio_dev);
		if (playing_melody || cur_samples_rem > 0U) {
			active = true;
		}
		SDL_UnlockAudioDevice(audio_dev);
	}
	return active;
}
