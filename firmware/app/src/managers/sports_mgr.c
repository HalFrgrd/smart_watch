/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Sports Workout Session Manager & 5-Second HSSF Heart Rate Aggregator
 *
 * Portable across both Zephyr RTOS (`__ZEPHYR__`) and the host SDL2 simulator.
 */

#include "managers/sports_mgr.h"
#include "managers/flash_log.h"
#include "managers/time_mgr.h"

#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/util.h>

#if defined(__ZEPHYR__)
#include <zephyr/settings/settings.h>
#include <zephyr/sys/printk.h>
#define SPORTS_LOG(...) printk(__VA_ARGS__)
#define SPORTS_SID_SETTINGS_KEY "sw/sports_sid"
#else
#include <stdio.h>
#define SPORTS_LOG(...) printf(__VA_ARGS__)
#endif

#define SPORTS_HR_WINDOW_MS 5000LL

struct hr_window_flush {
	bool valid;
	uint32_t session_id;
	uint8_t avg_bpm;
	uint8_t min_bpm;
	uint8_t max_bpm;
	uint8_t samples;
};

#if defined(__ZEPHYR__)
static K_MUTEX_DEFINE(sports_mutex);
static void sports_hr_work_fn(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(sports_hr_work, sports_hr_work_fn);
#define SPORTS_LOCK()   (void)k_mutex_lock(&sports_mutex, K_FOREVER)
#define SPORTS_UNLOCK() (void)k_mutex_unlock(&sports_mutex)
#else
#define SPORTS_LOCK()   do { } while (0)
#define SPORTS_UNLOCK() do { } while (0)
#endif

static enum sports_session_state cur_state = SPORTS_SESSION_IDLE;
static uint32_t cur_session_id;
static uint32_t next_session_id = 1U;
static int64_t cur_start_utc_sec;
static int64_t accum_active_ms;
static int64_t run_segment_start_ms;

/* 5-second HR aggregation bucket */
static int64_t hr_bucket_start_ms;
static uint32_t hr_bucket_sum;
static uint16_t hr_bucket_min;
static uint16_t hr_bucket_max;
static uint8_t hr_bucket_samples;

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

/* Live session running summary + waveform (captured into RAM history on SAVE) */
static uint32_t sess_hr_weighted_sum;
static uint32_t sess_hr_samples;
static uint8_t sess_hr_min;
static uint8_t sess_hr_max;
static struct sports_hr_sampler live_sampler;

/* Recent saved workout history (index 0 = newest) */
static struct sports_history_entry history[SPORTS_HISTORY_MAX];
static size_t history_count;
static struct sports_history_entry boot_load_buf[SPORTS_HISTORY_MAX];
static struct sports_history_entry save_snap_buf[SPORTS_HISTORY_MAX];

/* =========================================================================
 * Dyadic HR Waveform Compressor (Arbitrary Length -> 29..58 Points)
 * ========================================================================= */
static void sports_hr_sampler_reset(struct sports_hr_sampler *s)
{
	if (s == NULL) {
		return;
	}
	memset(s, 0, sizeof(*s));
	s->stride = 1U;
}

static void sampler_compact(struct sports_hr_sampler *s)
{
	const uint8_t half = (uint8_t)(SPORTS_GRAPH_MAX_PTS / 2U);

	for (uint8_t i = 0U; i < half; i++) {
		uint8_t a = (uint8_t)(i * 2U);
		uint8_t b = (uint8_t)(a + 1U);
		uint32_t sum = s->bucket_sum[a] + s->bucket_sum[b];
		uint32_t w = (uint32_t)s->bucket_weight[a] + (uint32_t)s->bucket_weight[b];

		if (w > UINT16_MAX) {
			sum >>= 1U;
			w >>= 1U;
			if (w == 0U) {
				w = 1U;
			}
		}
		s->bucket_sum[i] = sum;
		s->bucket_weight[i] = (uint16_t)w;
	}
	s->filled = half;
	if (s->stride < 32768U) {
		s->stride = (uint16_t)(s->stride * 2U);
	}
}

static void sports_hr_sampler_push(struct sports_hr_sampler *s, uint8_t avg_bpm, uint8_t samples)
{
	if (s == NULL || avg_bpm == 0U) {
		return;
	}
	if (s->stride == 0U) {
		s->stride = 1U;
	}

	uint16_t w = (samples > 0U) ? (uint16_t)samples : 1U;
	uint32_t new_w = (uint32_t)s->cur_weight + (uint32_t)w;

	s->cur_sum += (uint32_t)avg_bpm * (uint32_t)w;
	if (new_w > UINT16_MAX) {
		s->cur_sum >>= 1U;
		new_w >>= 1U;
		if (new_w == 0U) {
			new_w = 1U;
		}
	}
	s->cur_weight = (uint16_t)new_w;
	s->cur_recs++;

	/* Compact BEFORE comparing cur_recs against stride so newly doubled stride applies immediately */
	if (s->filled >= SPORTS_GRAPH_MAX_PTS) {
		sampler_compact(s);
	}

	if (s->cur_recs >= s->stride) {
		s->bucket_sum[s->filled] = s->cur_sum;
		s->bucket_weight[s->filled] = s->cur_weight;
		s->filled++;
		s->cur_sum = 0U;
		s->cur_weight = 0U;
		s->cur_recs = 0U;
	}
}

static void sports_hr_sampler_finish(const struct sports_hr_sampler *s,
				     uint8_t *points_out, uint8_t *count_out)
{
	if (count_out != NULL) {
		*count_out = 0U;
	}
	if (s == NULL || points_out == NULL || count_out == NULL) {
		return;
	}

	uint8_t out_n = 0U;

	for (uint8_t i = 0U; i < s->filled && out_n < SPORTS_GRAPH_MAX_PTS; i++) {
		uint16_t w = s->bucket_weight[i];

		if (w > 0U) {
			uint32_t v = (s->bucket_sum[i] + (uint32_t)(w / 2U)) / (uint32_t)w;

			points_out[out_n++] = (uint8_t)CLAMP(v, 1U, 255U);
		}
	}
	if (s->cur_weight > 0U && out_n < SPORTS_GRAPH_MAX_PTS) {
		uint32_t v = (s->cur_sum + (uint32_t)(s->cur_weight / 2U)) /
			     (uint32_t)s->cur_weight;

		points_out[out_n++] = (uint8_t)CLAMP(v, 1U, 255U);
	}
	*count_out = out_n;
}

static void reset_live_summary_locked(void)
{
	sess_hr_weighted_sum = 0U;
	sess_hr_samples = 0U;
	sess_hr_min = 0U;
	sess_hr_max = 0U;
	sports_hr_sampler_reset(&live_sampler);
}

static void record_hr_window_locked(const struct hr_window_flush *w)
{
	if (w == NULL || !w->valid || w->avg_bpm == 0U) {
		return;
	}
	uint32_t wt = (w->samples > 0U) ? (uint32_t)w->samples : 1U;

	sess_hr_weighted_sum += (uint32_t)w->avg_bpm * wt;
	sess_hr_samples += wt;
	if (w->min_bpm > 0U && (sess_hr_min == 0U || w->min_bpm < sess_hr_min)) {
		sess_hr_min = w->min_bpm;
	}
	if (w->max_bpm > sess_hr_max) {
		sess_hr_max = w->max_bpm;
	}
	sports_hr_sampler_push(&live_sampler, w->avg_bpm, w->samples);
}

static void history_prepend_locked(const struct sports_history_entry *entry)
{
	if (entry == NULL) {
		return;
	}
	/* Replace existing entry if same session_id is already present */
	for (size_t i = 0U; i < history_count; i++) {
		if (history[i].session_id == entry->session_id && entry->session_id != 0U) {
			if (i > 0U) {
				memmove(&history[1], &history[0], i * sizeof(history[0]));
			}
			history[0] = *entry;
			return;
		}
	}

	size_t keep = (history_count < SPORTS_HISTORY_MAX)
		? history_count
		: (SPORTS_HISTORY_MAX - 1U);

	if (keep > 0U) {
		memmove(&history[1], &history[0], keep * sizeof(history[0]));
	}
	history[0] = *entry;
	if (history_count < SPORTS_HISTORY_MAX) {
		history_count++;
	}
}

static void reset_hr_bucket_locked(int64_t now_ms)
{
	hr_bucket_start_ms = now_ms;
	hr_bucket_sum = 0U;
	hr_bucket_min = UINT16_MAX;
	hr_bucket_max = 0U;
	hr_bucket_samples = 0U;
}

static struct hr_window_flush take_hr_bucket_locked(int64_t now_ms)
{
	struct hr_window_flush out = { 0 };

	if (hr_bucket_samples > 0U && cur_session_id > 0U) {
		uint32_t avg = (hr_bucket_sum + (uint32_t)(hr_bucket_samples / 2U)) /
			       (uint32_t)hr_bucket_samples;

		out.valid = true;
		out.session_id = cur_session_id;
		out.avg_bpm = (uint8_t)CLAMP(avg, 1U, 255U);
		out.min_bpm = (uint8_t)CLAMP(hr_bucket_min, 1U, 255U);
		out.max_bpm = (uint8_t)CLAMP(hr_bucket_max, 1U, 255U);
		out.samples = hr_bucket_samples;
		record_hr_window_locked(&out);
	}
	reset_hr_bucket_locked(now_ms);
	return out;
}

static void emit_hr_window(const struct hr_window_flush *w)
{
	if (w == NULL || !w->valid) {
		return;
	}
	(void)flash_log_append_sports_hr(w->session_id, w->avg_bpm,
					 w->min_bpm, w->max_bpm, w->samples);
}

#if defined(__ZEPHYR__)
static void sports_hr_work_fn(struct k_work *work)
{
	ARG_UNUSED(work);
	sports_mgr_tick();
}
#endif

int sports_mgr_init(void)
{
#if defined(__ZEPHYR__)
	if (IS_ENABLED(CONFIG_SETTINGS)) {
		uint32_t saved_sid = 0U;

		if (settings_load_one(SPORTS_SID_SETTINGS_KEY, &saved_sid, sizeof(saved_sid)) ==
		    (ssize_t)sizeof(saved_sid) && saved_sid > 0U) {
			next_session_id = saved_sid;
		}
	}
#endif
	SPORTS_LOCK();
	cur_state = SPORTS_SESSION_IDLE;
	cur_session_id = 0U;
	cur_start_utc_sec = 0LL;
	accum_active_ms = 0LL;
	run_segment_start_ms = 0LL;
	history_count = 0U;
	memset(history, 0, sizeof(history));
	reset_hr_bucket_locked(k_uptime_get());
	reset_live_summary_locked();
	SPORTS_UNLOCK();
	return 0;
}

void sports_mgr_on_flash_log_ready(void)
{
	size_t loaded = flash_log_load_sports_history(boot_load_buf, SPORTS_HISTORY_MAX);
	bool need_resave = false;
	size_t resave_cnt = 0U;

	SPORTS_LOCK();
	bool had_live = (history_count > 0U);
	uint32_t max_sid = 0U;

	for (size_t i = 0U; i < loaded; i++) {
		if (boot_load_buf[i].session_id > max_sid) {
			max_sid = boot_load_buf[i].session_id;
		}
		if (history_count >= SPORTS_HISTORY_MAX) {
			continue;
		}
		bool dup = false;

		for (size_t j = 0U; j < history_count; j++) {
			if (history[j].session_id == boot_load_buf[i].session_id &&
			    boot_load_buf[i].session_id != 0U) {
				dup = true;
				break;
			}
		}
		if (!dup) {
			history[history_count++] = boot_load_buf[i];
		}
	}
	if (max_sid >= next_session_id && max_sid < UINT32_MAX) {
		next_session_id = max_sid + 1U;
	}
	if (had_live) {
		/* Persist any workout saved before /lfs finished mounting */
		resave_cnt = history_count;
		memcpy(boot_load_buf, history, resave_cnt * sizeof(history[0]));
		need_resave = true;
	}
	SPORTS_UNLOCK();

	if (need_resave) {
		(void)flash_log_save_sports_history(boot_load_buf, resave_cnt);
	}
}

void sports_mgr_start(void)
{
	int64_t now_ms = k_uptime_get();
	int64_t utc_sec = 0LL;

	if (time_mgr_get_source() != WATCH_TIME_SRC_UNSET) {
		int64_t utc_ms = time_mgr_get_utc_epoch_ms();

		if (utc_ms >= 1700000000000LL) {
			utc_sec = utc_ms / 1000LL;
		}
	}

	uint32_t sid = 0U;
	uint32_t next_to_save = 0U;

	SPORTS_LOCK();
	if (cur_state != SPORTS_SESSION_IDLE) {
		SPORTS_UNLOCK();
		return;
	}
	sid = (next_session_id == 0U) ? 1U : next_session_id;
	next_session_id = (sid == UINT32_MAX) ? 1U : (sid + 1U);
	next_to_save = next_session_id;

	cur_session_id = sid;
	cur_start_utc_sec = utc_sec;
	accum_active_ms = 0LL;
	run_segment_start_ms = now_ms;
	reset_hr_bucket_locked(now_ms);
	reset_live_summary_locked();
	cur_state = SPORTS_SESSION_RUNNING;
	SPORTS_UNLOCK();

#if defined(__ZEPHYR__)
	if (IS_ENABLED(CONFIG_SETTINGS)) {
		(void)settings_save_one(SPORTS_SID_SETTINGS_KEY, &next_to_save,
					sizeof(next_to_save));
	}
	(void)k_work_reschedule(&sports_hr_work, K_MSEC(SPORTS_HR_WINDOW_MS));
#else
	ARG_UNUSED(next_to_save);
#endif

	(void)flash_log_append_sports_event(sid, "START");
	SPORTS_LOG("[SPORTS] Session #%u START\n", (unsigned int)sid);
}

void sports_mgr_pause(void)
{
	int64_t now_ms = k_uptime_get();
	uint32_t sid = 0U;
	struct hr_window_flush partial = { 0 };

	SPORTS_LOCK();
	if (cur_state != SPORTS_SESSION_RUNNING) {
		SPORTS_UNLOCK();
		return;
	}
	if (now_ms > run_segment_start_ms) {
		accum_active_ms += (now_ms - run_segment_start_ms);
	}
	sid = cur_session_id;
	partial = take_hr_bucket_locked(now_ms);
	cur_state = SPORTS_SESSION_PAUSED;
	SPORTS_UNLOCK();

#if defined(__ZEPHYR__)
	(void)k_work_cancel_delayable(&sports_hr_work);
#endif

	emit_hr_window(&partial);
	(void)flash_log_append_sports_event(sid, "PAUSE");
	SPORTS_LOG("[SPORTS] Session #%u PAUSE (active=%us)\n",
		   (unsigned int)sid, (unsigned int)(accum_active_ms / 1000LL));
}

void sports_mgr_resume(void)
{
	int64_t now_ms = k_uptime_get();
	uint32_t sid = 0U;

	SPORTS_LOCK();
	if (cur_state != SPORTS_SESSION_PAUSED) {
		SPORTS_UNLOCK();
		return;
	}
	sid = cur_session_id;
	run_segment_start_ms = now_ms;
	reset_hr_bucket_locked(now_ms);
	cur_state = SPORTS_SESSION_RUNNING;
	SPORTS_UNLOCK();

#if defined(__ZEPHYR__)
	(void)k_work_reschedule(&sports_hr_work, K_MSEC(SPORTS_HR_WINDOW_MS));
#endif

	(void)flash_log_append_sports_event(sid, "RESUME");
	SPORTS_LOG("[SPORTS] Session #%u RESUME\n", (unsigned int)sid);
}

void sports_mgr_end_save(void)
{
	int64_t now_ms = k_uptime_get();
	uint32_t sid = 0U;
	uint32_t total_s = 0U;
	struct hr_window_flush partial = { 0 };

	SPORTS_LOCK();
	if (cur_state == SPORTS_SESSION_IDLE) {
		SPORTS_UNLOCK();
		return;
	}
	if (cur_state == SPORTS_SESSION_RUNNING && now_ms > run_segment_start_ms) {
		accum_active_ms += (now_ms - run_segment_start_ms);
		partial = take_hr_bucket_locked(now_ms);
	} else {
		reset_hr_bucket_locked(now_ms);
	}
	sid = cur_session_id;
	total_s = (uint32_t)(accum_active_ms / 1000LL);

	struct sports_history_entry saved = { 0 };

	saved.session_id = sid;
	saved.start_utc_sec = cur_start_utc_sec;
	saved.duration_sec = total_s;
	if (sess_hr_samples > 0U) {
		uint32_t avg = (sess_hr_weighted_sum + (sess_hr_samples / 2U)) / sess_hr_samples;

		saved.avg_bpm = (uint8_t)CLAMP(avg, 1U, 255U);
		saved.min_bpm = (sess_hr_min > 0U) ? sess_hr_min : saved.avg_bpm;
		saved.max_bpm = (sess_hr_max > 0U) ? sess_hr_max : saved.avg_bpm;
		saved.hr_samples = (sess_hr_samples > UINT16_MAX)
			? UINT16_MAX
			: (uint16_t)sess_hr_samples;
		sports_hr_sampler_finish(&live_sampler, saved.hr_points, &saved.hr_point_count);
	}
	history_prepend_locked(&saved);

	size_t save_cnt = history_count;

	if (save_cnt > 0U) {
		memcpy(save_snap_buf, history, save_cnt * sizeof(history[0]));
	}

	cur_state = SPORTS_SESSION_IDLE;
	cur_session_id = 0U;
	cur_start_utc_sec = 0LL;
	accum_active_ms = 0LL;
	run_segment_start_ms = 0LL;
	reset_live_summary_locked();
	SPORTS_UNLOCK();

#if defined(__ZEPHYR__)
	(void)k_work_cancel_delayable(&sports_hr_work);
#endif

	emit_hr_window(&partial);
	(void)flash_log_append_sports_event(sid, "END");
	(void)flash_log_save_sports_history(save_snap_buf, save_cnt);
	SPORTS_LOG("[SPORTS] Session #%u END (saved, active=%us)\n",
		   (unsigned int)sid, (unsigned int)total_s);
}

void sports_mgr_end_discard(void)
{
	int64_t now_ms = k_uptime_get();
	uint32_t sid = 0U;

	SPORTS_LOCK();
	if (cur_state == SPORTS_SESSION_IDLE) {
		SPORTS_UNLOCK();
		return;
	}
	sid = cur_session_id;
	reset_hr_bucket_locked(now_ms);
	reset_live_summary_locked();
	cur_state = SPORTS_SESSION_IDLE;
	cur_session_id = 0U;
	cur_start_utc_sec = 0LL;
	accum_active_ms = 0LL;
	run_segment_start_ms = 0LL;
	SPORTS_UNLOCK();

#if defined(__ZEPHYR__)
	(void)k_work_cancel_delayable(&sports_hr_work);
#endif

	(void)flash_log_append_sports_event(sid, "DISCARD");
	SPORTS_LOG("[SPORTS] Session #%u DISCARD\n", (unsigned int)sid);
}

void sports_mgr_on_hr_sample(uint16_t bpm, bool valid)
{
	if (!valid || bpm == 0U) {
		return;
	}

	uint16_t clamped = CLAMP(bpm, 1U, 255U);
	int64_t now_ms = k_uptime_get();
	struct hr_window_flush to_emit = { 0 };

	SPORTS_LOCK();
	if (cur_state != SPORTS_SESSION_RUNNING) {
		SPORTS_UNLOCK();
		return;
	}

	if (hr_bucket_samples == 0U) {
		hr_bucket_start_ms = now_ms;
		hr_bucket_min = clamped;
		hr_bucket_max = clamped;
	} else {
		if (clamped < hr_bucket_min) {
			hr_bucket_min = clamped;
		}
		if (clamped > hr_bucket_max) {
			hr_bucket_max = clamped;
		}
	}
	hr_bucket_sum += clamped;
	if (hr_bucket_samples < 255U) {
		hr_bucket_samples++;
	}

	if ((now_ms - hr_bucket_start_ms) >= SPORTS_HR_WINDOW_MS) {
		to_emit = take_hr_bucket_locked(now_ms);
	}
	SPORTS_UNLOCK();

	emit_hr_window(&to_emit);
}

void sports_mgr_tick(void)
{
	int64_t now_ms = k_uptime_get();
	struct hr_window_flush to_emit = { 0 };
	bool still_running = false;

	SPORTS_LOCK();
	if (cur_state == SPORTS_SESSION_RUNNING) {
		still_running = true;
		if ((now_ms - hr_bucket_start_ms) >= SPORTS_HR_WINDOW_MS) {
			to_emit = take_hr_bucket_locked(now_ms);
		}
	}
	SPORTS_UNLOCK();

	emit_hr_window(&to_emit);

#if defined(__ZEPHYR__)
	if (still_running) {
		(void)k_work_reschedule(&sports_hr_work, K_MSEC(SPORTS_HR_WINDOW_MS));
	}
#else
	ARG_UNUSED(still_running);
#endif
}

void sports_mgr_finalize_before_shutdown(void)
{
	if (sports_mgr_is_active()) {
		sports_mgr_end_save();
	}
}

enum sports_session_state sports_mgr_get_state(void)
{
	SPORTS_LOCK();
	enum sports_session_state st = cur_state;

	SPORTS_UNLOCK();
	return st;
}

bool sports_mgr_is_active(void)
{
	return sports_mgr_get_state() != SPORTS_SESSION_IDLE;
}

uint32_t sports_mgr_get_elapsed_sec(void)
{
	int64_t now_ms = k_uptime_get();
	int64_t total_ms = 0LL;

	SPORTS_LOCK();
	total_ms = accum_active_ms;
	if (cur_state == SPORTS_SESSION_RUNNING && now_ms > run_segment_start_ms) {
		total_ms += (now_ms - run_segment_start_ms);
	}
	SPORTS_UNLOCK();

	return (total_ms > 0LL) ? (uint32_t)(total_ms / 1000LL) : 0U;
}

void sports_mgr_get_snapshot(struct sports_session_snapshot *out)
{
	if (out == NULL) {
		return;
	}
	int64_t now_ms = k_uptime_get();

	SPORTS_LOCK();
	out->state = cur_state;
	out->session_id = cur_session_id;
	int64_t total_ms = accum_active_ms;

	if (cur_state == SPORTS_SESSION_RUNNING && now_ms > run_segment_start_ms) {
		total_ms += (now_ms - run_segment_start_ms);
	}
	out->elapsed_sec = (total_ms > 0LL) ? (uint32_t)(total_ms / 1000LL) : 0U;
	SPORTS_UNLOCK();
}

const char *sports_mgr_state_str(enum sports_session_state state)
{
	switch (state) {
	case SPORTS_SESSION_RUNNING: return "RUNNING";
	case SPORTS_SESSION_PAUSED:  return "PAUSED";
	case SPORTS_SESSION_IDLE:
	default:                     return "IDLE";
	}
}

size_t sports_mgr_get_history_count(void)
{
	SPORTS_LOCK();
	size_t n = history_count;

	SPORTS_UNLOCK();
	return n;
}

bool sports_mgr_get_history_at(size_t idx, struct sports_history_entry *out)
{
	bool ok = false;

	SPORTS_LOCK();
	if (idx < history_count && out != NULL) {
		*out = history[idx];
		ok = true;
	}
	SPORTS_UNLOCK();
	return ok;
}
