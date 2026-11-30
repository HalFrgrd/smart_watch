/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Internal interface between simulator host driver, framebuffer, and mock managers.
 */

#ifndef SMARTWATCH_SIM_INTERNAL_H_
#define SMARTWATCH_SIM_INTERNAL_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "app_mgr/watch_app.h"
#include "events/watch_events.h"
#include "managers/feedback_mgr.h"

/* Framebuffer & screenshot helpers (`sim_fb.c`) */
void sim_fb_to_argb8888(uint32_t *dst_argb, bool backlight_on);
int sim_fb_save_bmp(const char *path, int scale, bool backlight_on);

/* Registered watch apps (`sim_mocks.c`) */
size_t sim_get_app_count(void);
const struct watch_app_api *sim_get_app_at(size_t idx);

/* Mock manager hooks & interactive state controls (`sim_mocks.c`) */
void sim_mocks_init(void);
void sim_mocks_tick(void);
void sim_mocks_toggle_usb(void);
void sim_mocks_toggle_ble_connected(void);
void sim_mocks_toggle_hr_connected(void);
void sim_mocks_adjust_hr_bpm(int delta_bpm);
void sim_mocks_hr_populate_scan_now(void);
void sim_mocks_hr_force_connect_demo(uint16_t bpm, uint8_t batt_pct);
void sim_mocks_hr_force_disconnect(void);
void sim_mocks_hr_clear_saved(void);
void sim_mocks_adjust_soc(int delta_pct);
void sim_mocks_cycle_chg_state(void);
void sim_mocks_advance_minute(void);
void sim_mocks_set_cube_drag_gyro(float gx_rads, float gy_rads, float gz_rads, bool dragging);
void sim_mocks_toggle_cube_autospin(void);
void sim_mocks_inject_bmi_event(void);
void sim_mocks_preview_radar_sync(uint16_t loaded_rows);
void sim_mocks_finish_radar_sync(void);

/* SDL2 buzzer synthesizer (`sim_audio.c`) */
void sim_audio_init(void);
void sim_audio_shutdown(void);
void sim_audio_play_tone(uint16_t freq_hz, uint16_t dur_ms, float duty);
void sim_audio_play_morning_mood(void);
void sim_audio_play_tune(enum watch_tune_id tune);
void sim_audio_toggle_tune_play_pause(enum watch_tune_id tune);
enum watch_tune_state sim_audio_get_tune_state(enum watch_tune_id *active_tune_out,
					       uint8_t *progress_pct_out);
void sim_audio_stop(void);
void sim_audio_toggle_mute(void);
bool sim_audio_is_muted(void);
bool sim_audio_is_active(void);

/* Callback fired whenever a mock manager publishes an updated zbus event */
void sim_notify_event(enum watch_event_kind kind, const union watch_zbus_msg_buf *data);

#endif /* SMARTWATCH_SIM_INTERNAL_H_ */
