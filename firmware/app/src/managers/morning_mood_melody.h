/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Shared Buzzer Melody Library (Firmware PWM20 + Desktop SDL2 Simulator):
 *   0. Edvard Grieg  — "Morning Mood" (Peer Gynt, Op. 46 No. 1)
 *   1. Darude        — "Sandstorm"
 *   2. John Williams — "The Imperial March" (Star Wars)
 *   3. C418          — "Sweden" (Minecraft - Calm 3)
 *   4. C418          — "Wet Hands" (Minecraft)
 *
 * Pitched in octaves 5–7 (587–3136 Hz) for crisp acoustic output on the
 * CMT-4023S-SMT-TR magnetic watch buzzer.
 */

#ifndef SMARTWATCH_MORNING_MOOD_MELODY_H_
#define SMARTWATCH_MORNING_MOOD_MELODY_H_

#include <stddef.h>
#include <stdint.h>

struct melody_note {
	uint16_t freq_hz; /* 0 = rest */
	uint16_t dur_ms;
};

struct watch_tune_def {
	const char *title;
	const struct melody_note *notes;
	size_t note_count;
	uint16_t gap_ms;
	uint8_t duty_div; /* 2 = 50% max-SPL square wave; 5 = 20% normal musical duty */
};

/* Chromatic pitches across Octaves 5, 6, and 7 (Hz) */
#define NOTE_REST    0U
#define NOTE_A5      880U
#define NOTE_AS5     932U
#define NOTE_B5      988U

#define NOTE_C6      1047U
#define NOTE_CS6     1109U
#define NOTE_D6      1175U
#define NOTE_DS6     1245U
#define NOTE_EB6     1245U
#define NOTE_E6      1319U
#define NOTE_F6      1397U
#define NOTE_FS6     1480U
#define NOTE_G6      1568U
#define NOTE_GS6     1661U
#define NOTE_A6      1760U
#define NOTE_AS6     1865U
#define NOTE_BB6     1865U
#define NOTE_B6      1976U

#define NOTE_C7      2093U
#define NOTE_CS7     2217U
#define NOTE_D7      2349U
#define NOTE_DS7     2489U
#define NOTE_EB7     2489U
#define NOTE_E7      2637U
#define NOTE_F7      2794U
#define NOTE_FS7     2960U
#define NOTE_G7      3136U
#define NOTE_A7      3520U
#define NOTE_B7      3951U /* Right on CMT-4023S-SMT-TR 4.0 kHz resonant peak! */
#define NOTE_D8      4699U
#define NOTE_E8      5274U

#define NOTE_GAP_MS  22U

/* =========================================================================
 * 0. Edvard Grieg — "Morning Mood" (Peer Gynt, Op. 46 No. 1)
 * ========================================================================= */
#define BEAT_8TH     210U
#define BEAT_16TH    105U
#define BEAT_DQ      630U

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

/* =========================================================================
 * 1. Darude — "Sandstorm" (136 BPM B-minor synth lead riff)
 * ========================================================================= */
#define SS_16   110U
#define SS_8    220U

static const struct melody_note sandstorm_notes[] = {
	/* Riff Cycle 1: B6 x5 -> B6 x7 -> E7 x7 -> D7 x7 -> A6 x2 */
	{ NOTE_B6, SS_16 }, { NOTE_B6, SS_16 }, { NOTE_B6, SS_16 }, { NOTE_B6, SS_16 }, { NOTE_B6, SS_8 },
	{ NOTE_B6, SS_16 }, { NOTE_B6, SS_16 }, { NOTE_B6, SS_16 }, { NOTE_B6, SS_16 },
	{ NOTE_B6, SS_16 }, { NOTE_B6, SS_16 }, { NOTE_B6, SS_8  },
	{ NOTE_E7, SS_16 }, { NOTE_E7, SS_16 }, { NOTE_E7, SS_16 }, { NOTE_E7, SS_16 },
	{ NOTE_E7, SS_16 }, { NOTE_E7, SS_16 }, { NOTE_E7, SS_8  },
	{ NOTE_D7, SS_16 }, { NOTE_D7, SS_16 }, { NOTE_D7, SS_16 }, { NOTE_D7, SS_16 },
	{ NOTE_D7, SS_16 }, { NOTE_D7, SS_16 }, { NOTE_D7, SS_8  },
	{ NOTE_A6, SS_16 }, { NOTE_A6, SS_8  },
	/* Phrase B: B6 x5 -> B6 x7 -> E7 x2 -> B6 x5 -> B6 x7 -> F#6 x2 */
	{ NOTE_B6, SS_16 }, { NOTE_B6, SS_16 }, { NOTE_B6, SS_16 }, { NOTE_B6, SS_16 }, { NOTE_B6, SS_8 },
	{ NOTE_B6, SS_16 }, { NOTE_B6, SS_16 }, { NOTE_B6, SS_16 }, { NOTE_B6, SS_16 },
	{ NOTE_B6, SS_16 }, { NOTE_B6, SS_16 }, { NOTE_B6, SS_8  },
	{ NOTE_E7, SS_16 }, { NOTE_E7, SS_8  },
	{ NOTE_B6, SS_16 }, { NOTE_B6, SS_16 }, { NOTE_B6, SS_16 }, { NOTE_B6, SS_16 }, { NOTE_B6, SS_8 },
	{ NOTE_B6, SS_16 }, { NOTE_B6, SS_16 }, { NOTE_B6, SS_16 }, { NOTE_B6, SS_16 },
	{ NOTE_B6, SS_16 }, { NOTE_B6, SS_16 }, { NOTE_B6, SS_8  },
	{ NOTE_FS6, SS_16 }, { NOTE_FS6, SS_8 },
	/* Riff Cycle 2 finale */
	{ NOTE_B6, SS_16 }, { NOTE_B6, SS_16 }, { NOTE_B6, SS_16 }, { NOTE_B6, SS_16 }, { NOTE_B6, SS_8 },
	{ NOTE_E7, SS_16 }, { NOTE_E7, SS_16 }, { NOTE_E7, SS_16 }, { NOTE_E7, SS_16 }, { NOTE_E7, SS_8 },
	{ NOTE_D7, SS_16 }, { NOTE_D7, SS_16 }, { NOTE_D7, SS_16 }, { NOTE_D7, SS_16 }, { NOTE_D7, SS_8 },
	{ NOTE_A6, SS_16 }, { NOTE_A6, SS_16 }, { NOTE_B6, 440U  },
};

/* =========================================================================
 * 2. John Williams — "The Imperial March" (Star Wars, G Minor ~104 BPM)
 * ========================================================================= */
#define IM_Q    540U
#define IM_DE   405U
#define IM_16   135U
#define IM_8    270U
#define IM_H    1080U

static const struct melody_note imperial_march_notes[] = {
	/* Bar 1-2: G G G Eb-Bb | G Eb-Bb G */
	{ NOTE_G6,  IM_Q  }, { NOTE_G6,  IM_Q  }, { NOTE_G6,  IM_Q  },
	{ NOTE_EB6, IM_DE }, { NOTE_BB6, IM_16 },
	{ NOTE_G6,  IM_Q  }, { NOTE_EB6, IM_DE }, { NOTE_BB6, IM_16 }, { NOTE_G6, IM_H },
	/* Bar 3-4: D7 D7 D7 Eb7-Bb6 | F#6 Eb6-Bb6 G6 */
	{ NOTE_D7,  IM_Q  }, { NOTE_D7,  IM_Q  }, { NOTE_D7,  IM_Q  },
	{ NOTE_EB7, IM_DE }, { NOTE_BB6, IM_16 },
	{ NOTE_FS6, IM_Q  }, { NOTE_EB6, IM_DE }, { NOTE_BB6, IM_16 }, { NOTE_G6, IM_H },
	/* Bar 5-6: G7 G6-G6 G7 F#7-F7 | E7-Eb7-E7 (rest) G#6 C#7 C7-B6 */
	{ NOTE_G7,  IM_Q  }, { NOTE_G6,  IM_DE }, { NOTE_G6,  IM_16 },
	{ NOTE_G7,  IM_Q  }, { NOTE_FS7, IM_DE }, { NOTE_F7,  IM_16 },
	{ NOTE_E7,  IM_16 }, { NOTE_EB7, IM_16 }, { NOTE_E7,  IM_8  },
	{ NOTE_REST, IM_8 }, { NOTE_GS6, IM_8  }, { NOTE_CS7, IM_Q  },
	{ NOTE_C7,  IM_DE }, { NOTE_B6,  IM_16 },
	/* Bar 7-8: Bb6-A6-Bb6 (rest) Eb6 F#6 Eb6-F#6 | Bb6 G6-Bb6 D7 (resolve) */
	{ NOTE_BB6, IM_16 }, { NOTE_A6,  IM_16 }, { NOTE_BB6, IM_8  },
	{ NOTE_REST, IM_8 }, { NOTE_EB6, IM_8  }, { NOTE_FS6, IM_Q  },
	{ NOTE_EB6, IM_DE }, { NOTE_BB6, IM_16 },
	{ NOTE_G6,  IM_Q  }, { NOTE_EB6, IM_DE }, { NOTE_BB6, IM_16 }, { NOTE_G6, IM_H },
};

/* =========================================================================
 * 3. C418 — "Sweden" (Minecraft - Calm 3)
 * ========================================================================= */
#define SW_Q    420U
#define SW_H    840U
#define SW_DH   1260U

static const struct melody_note mc_sweden_notes[] = {
	/* Opening harmonic chords / arpeggio motif */
	{ NOTE_A6,  SW_H  }, { NOTE_B6,  SW_H  }, { NOTE_FS6, SW_DH }, { NOTE_D6,  SW_H  },
	{ NOTE_G6,  SW_H  }, { NOTE_A6,  SW_H  }, { NOTE_E6,  SW_DH }, { NOTE_REST, SW_Q },
	/* Main nostalgic melody line */
	{ NOTE_FS6, SW_Q  }, { NOTE_A6,  SW_Q  }, { NOTE_B6,  SW_H  },
	{ NOTE_FS6, SW_H  }, { NOTE_E6,  SW_DH },
	{ NOTE_FS6, SW_Q  }, { NOTE_A6,  SW_Q  }, { NOTE_B6,  SW_H  },
	{ NOTE_D7,  SW_H  }, { NOTE_CS7, SW_H  }, { NOTE_A6,  SW_H  },
	{ NOTE_FS6, SW_Q  }, { NOTE_A6,  SW_Q  }, { NOTE_B6,  SW_H  },
	{ NOTE_FS6, SW_H  }, { NOTE_E6,  SW_H  }, { NOTE_D6,  SW_DH },
};

/* =========================================================================
 * 4. C418 — "Wet Hands" (Minecraft rolling A-major eighth-note arpeggio)
 * ========================================================================= */
#define WH_8    230U
#define WH_Q    460U
#define WH_H    920U

static const struct melody_note mc_wet_hands_notes[] = {
	/* Bar 1: A5 - E6 - A6 - B6 - C#7 - B6 - A6 - E6 */
	{ NOTE_A5,  WH_8 }, { NOTE_E6,  WH_8 }, { NOTE_A6,  WH_8 }, { NOTE_B6,  WH_8 },
	{ NOTE_CS7, WH_8 }, { NOTE_B6,  WH_8 }, { NOTE_A6,  WH_8 }, { NOTE_E6,  WH_8 },
	/* Bar 2: D6 - A6 - D7 - E7 - F#7 - E7 - C#7 - B6 */
	{ NOTE_D6,  WH_8 }, { NOTE_A6,  WH_8 }, { NOTE_D7,  WH_8 }, { NOTE_E7,  WH_8 },
	{ NOTE_FS7, WH_8 }, { NOTE_E7,  WH_8 }, { NOTE_CS7, WH_8 }, { NOTE_B6,  WH_8 },
	/* Bar 3: A5 - E6 - A6 - B6 - C#7 - E7 - C#7 - B6 */
	{ NOTE_A5,  WH_8 }, { NOTE_E6,  WH_8 }, { NOTE_A6,  WH_8 }, { NOTE_B6,  WH_8 },
	{ NOTE_CS7, WH_8 }, { NOTE_E7,  WH_8 }, { NOTE_CS7, WH_8 }, { NOTE_B6,  WH_8 },
	/* Bar 4: F#6 - C#7 - F#7 - E7 - C#7 - B6 - A6 - F#6 */
	{ NOTE_FS6, WH_8 }, { NOTE_CS7, WH_8 }, { NOTE_FS7, WH_8 }, { NOTE_E7,  WH_8 },
	{ NOTE_CS7, WH_8 }, { NOTE_B6,  WH_8 }, { NOTE_A6,  WH_8 }, { NOTE_FS6, WH_8 },
	/* Bar 5-6: Resolve on Dmaj7 -> E6 -> A6 */
	{ NOTE_D6,  WH_8 }, { NOTE_A6,  WH_8 }, { NOTE_CS7, WH_8 }, { NOTE_E7,  WH_Q },
	{ NOTE_D7,  WH_8 }, { NOTE_CS7, WH_8 }, { NOTE_B6,  WH_Q }, { NOTE_A6,  WH_H },
};

/* =========================================================================
 * 5. "MAX 4KHZ LOUD" — CMT-4023S-SMT-TR ~4.43 kHz Mounted Cavity-Resonance Showcase
 *    Driven at 50% duty cycle (`duty_div = 2`) directly on the 4435 Hz (C#8)
 *    mounted PCB/cavity acoustic resonance peak of the magnetic transducer.
 * ========================================================================= */
static const struct melody_note max_loud_4khz_notes[] = {
	/* 1. Piercing 4435 Hz resonant double-chirp alarm burst */
	{ 4435U, 85U }, { 4435U, 85U }, { NOTE_REST, 100U },
	{ 4435U, 85U }, { 4435U, 85U }, { NOTE_REST, 100U },
	{ 4435U, 85U }, { 4435U, 85U }, { 4435U, 240U }, { NOTE_REST, 110U },

	/* 2. Tight sweep across 4.25 -> 4.55 kHz locking onto 4435 Hz peak */
	{ 4250U, 55U }, { 4320U, 55U }, { 4380U, 55U }, { 4435U, 110U },
	{ 4480U, 80U }, { 4520U, 80U }, { 4480U, 80U }, { 4435U, 110U },
	{ 4380U, 55U }, { 4410U, 55U }, { 4435U, 220U },

	/* 3. High-SPL 4360 / 4490 Hz alternating dual-tone siren around 4435 Hz */
	{ 4360U, 150U }, { 4490U, 150U }, { 4360U, 150U }, { 4490U, 150U },
	{ 4400U, 150U }, { 4460U, 150U }, { 4435U, 280U }, { NOTE_REST, 90U },

	/* 4. Octave-8 Sandstorm Riff transposed onto C#8 = 4435 Hz (max SPL peak!) */
	{ 4435U, SS_16 }, { 4435U, SS_16 }, { 4435U, SS_16 }, { 4435U, SS_16 }, { 4435U, SS_8 },
	{ 4435U, SS_16 }, { 4435U, SS_16 }, { 4435U, SS_16 }, { 4435U, SS_16 },
	{ 4435U, SS_16 }, { 4435U, SS_16 }, { 4435U, SS_8  },
	{ 4699U, SS_16 }, { 4699U, SS_16 }, { 4699U, SS_16 }, { 4699U, SS_16 },
	{ 4699U, SS_16 }, { 4699U, SS_16 }, { 4699U, SS_8  },
	{ 4435U, SS_16 }, { 4435U, SS_16 }, { 4435U, SS_16 }, { 4435U, SS_16 },
	{ 4435U, SS_16 }, { 4435U, SS_16 }, { 4435U, SS_8  },
	{ 4186U, SS_16 }, { 4186U, SS_8  },
	{ 4435U, SS_16 }, { 4435U, SS_16 }, { 4435U, SS_16 }, { 4435U, SS_16 }, { 4435U, 480U },
};

static const struct watch_tune_def watch_tunes[] = {
	[0] = {
		.title = "MORNING MOOD",
		.notes = morning_mood_notes,
		.note_count = sizeof(morning_mood_notes) / sizeof(morning_mood_notes[0]),
		.gap_ms = 22U,
		.duty_div = 5U,
	},
	[1] = {
		.title = "SANDSTORM",
		.notes = sandstorm_notes,
		.note_count = sizeof(sandstorm_notes) / sizeof(sandstorm_notes[0]),
		.gap_ms = 24U,
		.duty_div = 5U,
	},
	[2] = {
		.title = "IMPERIAL",
		.notes = imperial_march_notes,
		.note_count = sizeof(imperial_march_notes) / sizeof(imperial_march_notes[0]),
		.gap_ms = 26U,
		.duty_div = 5U,
	},
	[3] = {
		.title = "MC: SWEDEN",
		.notes = mc_sweden_notes,
		.note_count = sizeof(mc_sweden_notes) / sizeof(mc_sweden_notes[0]),
		.gap_ms = 28U,
		.duty_div = 5U,
	},
	[4] = {
		.title = "MC: WET HANDS",
		.notes = mc_wet_hands_notes,
		.note_count = sizeof(mc_wet_hands_notes) / sizeof(mc_wet_hands_notes[0]),
		.gap_ms = 20U,
		.duty_div = 5U,
	},
	[5] = {
		.title = "MAX 4KHZ LOUD",
		.notes = max_loud_4khz_notes,
		.note_count = sizeof(max_loud_4khz_notes) / sizeof(max_loud_4khz_notes[0]),
		.gap_ms = 14U,
		.duty_div = 2U, /* 50% duty cycle square wave at 4.0 kHz resonance */
	},
};

#endif /* SMARTWATCH_MORNING_MOOD_MELODY_H_ */
