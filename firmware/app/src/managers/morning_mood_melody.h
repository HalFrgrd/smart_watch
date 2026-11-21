/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Shared Melody Table: Edvard Grieg — "Morning Mood" (Peer Gynt, Op. 46 No. 1)
 * Opening 8 bars in E Major (6/8 time), pitched in octaves 6–7 (1319–2637 Hz)
 * for crisp acoustic output on the CMT-4023S-SMT-TR watch buzzer (~10.1 s total).
 */

#ifndef SMARTWATCH_MORNING_MOOD_MELODY_H_
#define SMARTWATCH_MORNING_MOOD_MELODY_H_

#include <stdint.h>

struct melody_note {
	uint16_t freq_hz; /* 0 = rest */
	uint16_t dur_ms;
};

#define NOTE_E6      1319U
#define NOTE_FS6     1480U
#define NOTE_GS6     1661U
#define NOTE_A6      1760U
#define NOTE_B6      1976U
#define NOTE_CS7     2217U
#define NOTE_DS7     2489U
#define NOTE_E7      2637U

#define BEAT_8TH     210U
#define BEAT_16TH    105U
#define BEAT_DQ      630U /* Dotted quarter (3 eighths) */
#define NOTE_GAP_MS  22U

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

#endif /* SMARTWATCH_MORNING_MOOD_MELODY_H_ */
