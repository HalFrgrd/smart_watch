/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Sports Workout Session Manager & 5-Second HSSF Heart Rate Aggregator
 */

#ifndef SMARTWATCH_MANAGERS_SPORTS_MGR_H_
#define SMARTWATCH_MANAGERS_SPORTS_MGR_H_

#include <stdbool.h>
#include <stdint.h>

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

int sports_mgr_init(void);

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

#endif /* SMARTWATCH_MANAGERS_SPORTS_MGR_H_ */
