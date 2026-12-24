/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Sports Workout Session Manager & 5-Second HSSF Heart Rate Aggregator
 */

#ifndef SMARTWATCH_MANAGERS_SPORTS_MGR_H_
#define SMARTWATCH_MANAGERS_SPORTS_MGR_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define SPORTS_HISTORY_MAX   8U  /* Most recent saved workouts retained in RAM (newest first) */
#define SPORTS_GRAPH_MAX_PTS 58U /* Even point count for 2:1 dyadic HR waveform compaction */

enum sports_session_state {
	SPORTS_SESSION_IDLE    = 0,
	SPORTS_SESSION_RUNNING = 1,
	SPORTS_SESSION_PAUSED  = 2,
};

struct sports_session_snapshot {
	enum sports_session_state state;
	uint32_t session_id;
	uint32_t elapsed_sec; /* Active workout duration (excludes paused intervals) */
};

struct sports_history_entry {
	int64_t  start_utc_sec;    /* Unix UTC seconds at START (0 if clock unset) */
	uint32_t session_id;
	uint32_t duration_sec;     /* Active workout duration in seconds (excludes pauses) */
	uint16_t hr_samples;       /* Total 1 Hz HR samples recorded (saturated at UINT16_MAX) */
	uint8_t  avg_bpm;          /* Weighted average BPM across workout (0 if no HR) */
	uint8_t  min_bpm;          /* Minimum BPM observed (0 if no HR) */
	uint8_t  max_bpm;          /* Maximum BPM observed (0 if no HR) */
	uint8_t  hr_point_count;   /* Valid points in hr_points[] (0..SPORTS_GRAPH_MAX_PTS) */
	uint8_t  hr_points[SPORTS_GRAPH_MAX_PTS]; /* Chronological HR waveform (BPM) */
};

/* Fixed-RAM dyadic bucket compressor: streams arbitrary-length workouts into 29..58 points */
struct sports_hr_sampler {
	uint32_t bucket_sum[SPORTS_GRAPH_MAX_PTS];
	uint16_t bucket_weight[SPORTS_GRAPH_MAX_PTS];
	uint32_t cur_sum;
	uint16_t cur_weight;
	uint16_t cur_recs;
	uint16_t stride;
	uint8_t  filled;
};

int sports_mgr_init(void);

/* Loads recent saved workouts from the last 5 HSSF files once /lfs is mounted */
void sports_mgr_on_flash_log_ready(void);

void sports_mgr_start(void);
void sports_mgr_pause(void);
void sports_mgr_resume(void);
void sports_mgr_end_save(void);
void sports_mgr_end_discard(void);

/* Feed 1 Hz heart rate sample from hr_mgr (accumulated into 5s HSSF records while RUNNING) */
void sports_mgr_on_hr_sample(uint16_t bpm, bool valid);

/* Periodic tick (5s HSSF bucket flush); called from workqueue on Zephyr and sim_mocks_tick on sim */
void sports_mgr_tick(void);

/* Cleanly finalize any active/paused session with END before reboot/ship-mode */
void sports_mgr_finalize_before_shutdown(void);

enum sports_session_state sports_mgr_get_state(void);
bool sports_mgr_is_active(void);
uint32_t sports_mgr_get_elapsed_sec(void);
void sports_mgr_get_snapshot(struct sports_session_snapshot *out);
const char *sports_mgr_state_str(enum sports_session_state state);

/* Recent saved session history accessors (index 0 = newest) */
size_t sports_mgr_get_history_count(void);
bool sports_mgr_get_history_at(size_t idx, struct sports_history_entry *out);

/* Shared HR waveform downsampler helpers (used by both live sports_mgr and flash_log parser) */
void sports_hr_sampler_reset(struct sports_hr_sampler *s);
void sports_hr_sampler_push(struct sports_hr_sampler *s, uint8_t avg_bpm, uint8_t samples);
void sports_hr_sampler_finish(const struct sports_hr_sampler *s,
			      uint8_t *points_out, uint8_t *count_out);

#endif /* SMARTWATCH_MANAGERS_SPORTS_MGR_H_ */
