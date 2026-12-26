/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * SmartWatch rev13 Desktop UI Simulator (SDL2 + Headless BMP Screenshot Mode)
 *
 * Compiles the exact watch UI (`app/src/ui/` + `app/src/watch_apps/`) natively
 * on Linux with ~0.5 s rebuilds.
 *
 * Interactive Controls:
 *   Watch Buttons (keyboard OR click the 4 corner bezel buttons):
 *     Q (tap / hold 0.6s) : Top-Left     SW_2
 *     E                   : Top-Right    SW_1
 *     A                   : Bottom-Left  SW_3
 *     D                   : Bottom-Right SW_4
 *   Mock Hardware Shortcuts:
 *     U                   : Toggle USB Dock (VBUS / CHG)
 *     C                   : Toggle BLE Phone Connected (ADV <-> CON)
 *     [ / ]               : Decrease / Increase Battery SoC by 5%
 *     G                   : Cycle Charger State (IDLE / TRICKLE / CC / CV / FULL)
 *     T                   : Advance Clock +1 Minute
 *     L                   : Trigger 5s Backlight immediately
 *     Space               : Toggle 3D Cube auto-spin (or mouse-drag on screen!)
 *     P                   : Save screenshot of current screen to `sim/snapshot.bmp`
 *     Esc                 : Quit
 */

#include "sim_internal.h"
#include "hal/lpm013m126a.h"
#include "managers/feedback_mgr.h"
#include "managers/hr_mgr.h"
#include "managers/power_mgr.h"
#include "managers/sports_mgr.h"
#include "ui/night_moon_view.h"
#include "ui/notif_popup.h"
#include "ui/status_bar.h"
#include "watch_apps/media_app.h"
#include "watch_apps/settings_app.h"
#include "watch_apps/sports_app.h"
#include "watch_apps/weather_app.h"

#include <zephyr/kernel.h>
#include <SDL2/SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define LCD_SCALE   3
#define LCD_PX_W    ((int)LPM_WIDTH * LCD_SCALE)  /* 528 */
#define LCD_PX_H    ((int)LPM_HEIGHT * LCD_SCALE) /* 528 */
#define BEZEL_PAD_X 58
#define BEZEL_PAD_Y 44
#define WIN_W       (LCD_PX_W + 2 * BEZEL_PAD_X)  /* 644 */
#define WIN_H       (LCD_PX_H + 2 * BEZEL_PAD_Y)  /* 616 */

static size_t cur_app_idx;
static const struct watch_app_api *cur_app;
static bool dirty = true;
static bool sim_night_sleep;

static bool sim_seed_demo_dithered_moon(void)
{
	/* Generate a 144x144 Floyd-Steinberg dithered gibbous moon and stream via MON chunks */
	static float lum[NIGHT_MOON_H][NIGHT_MOON_W];
	static uint8_t packed[NIGHT_MOON_BYTES];
	const float r = 68.0f;
	const float cx = 71.5f;
	const float cy = 71.5f;

	for (int y = 0; y < (int)NIGHT_MOON_H; y++) {
		for (int x = 0; x < (int)NIGHT_MOON_W; x++) {
			float nx = ((float)x - cx) / r;
			float ny = ((float)y - cy) / r;
			float d2 = nx * nx + ny * ny;

			if (d2 > 1.0f) {
				lum[y][x] = 0.0f;
				continue;
			}
			float nz = sqrtf(1.0f - d2);
			/* Sun from upper-left-front -> ~92% gibbous phase */
			float dot = (-0.28f * nx) + (-0.08f * ny) + (0.956f * nz);
			if (dot < 0.0f) {
				dot = 0.0f;
			}
			/* Subtle lunar maria texture modulation */
			float maria = 0.5f + 0.28f * sinf(nx * 5.2f + ny * 2.4f) *
				      cosf(ny * 4.8f - nx * 1.7f) +
				      0.16f * sinf((nx - 0.25f) * 9.0f) * sinf((ny + 0.2f) * 7.5f);
			float albedo = 0.48f + 0.52f * CLAMP(maria, 0.0f, 1.0f);
			float val = powf(dot, 0.55f) * albedo;

			lum[y][x] = CLAMP(val, 0.0f, 1.0f);
		}
	}

	memset(packed, 0, sizeof(packed));
	for (int y = 0; y < (int)NIGHT_MOON_H; y++) {
		for (int x = 0; x < (int)NIGHT_MOON_W; x++) {
			float old_v = lum[y][x];
			float new_v = (old_v >= 0.5f) ? 1.0f : 0.0f;
			float err = old_v - new_v;

			if (new_v > 0.5f) {
				packed[y * NIGHT_MOON_ROW_BYTES + (x / 8)] |=
					(uint8_t)(0x80U >> (x & 7));
			}
			if (x + 1 < (int)NIGHT_MOON_W) {
				lum[y][x + 1] += err * (7.0f / 16.0f);
			}
			if (y + 1 < (int)NIGHT_MOON_H) {
				if (x > 0) {
					lum[y + 1][x - 1] += err * (3.0f / 16.0f);
				}
				lum[y + 1][x] += err * (5.0f / 16.0f);
				if (x + 1 < (int)NIGHT_MOON_W) {
					lum[y + 1][x + 1] += err * (1.0f / 16.0f);
				}
			}
		}
	}

	/* Stream in 12-row BLE chunks (220 B each) to exercise exact MON reassembly */
	bool committed = false;

	for (uint16_t row = 0U; row < NIGHT_MOON_H; row += 12U) {
		uint8_t pkt[4U + 12U * NIGHT_MOON_ROW_BYTES];

		pkt[0] = 'M';
		pkt[1] = 'O';
		pkt[2] = 'N';
		pkt[3] = (uint8_t)row;
		memcpy(&pkt[4], &packed[row * NIGHT_MOON_ROW_BYTES], 12U * NIGHT_MOON_ROW_BYTES);
		committed = night_moon_view_handle_chunk(pkt, sizeof(pkt));
	}
	return committed && night_moon_view_has_bitmap();
}

static void switch_app(size_t idx)
{
	size_t n = sim_get_app_count();

	if (n == 0U) {
		return;
	}
	idx %= n;
	const struct watch_app_api *next = sim_get_app_at(idx);

	if (next == NULL) {
		return;
	}
	if (cur_app != NULL && cur_app->on_exit != NULL) {
		cur_app->on_exit();
	}
	cur_app_idx = idx;
	cur_app = next;
	if (cur_app->on_enter != NULL) {
		cur_app->on_enter();
	}
	dirty = true;
}

void sim_notify_event(enum watch_event_kind kind, const union watch_zbus_msg_buf *data)
{
	if (cur_app != NULL && cur_app->on_event != NULL) {
		struct watch_app_event evt = { .kind = kind, .data = data };

		if (cur_app->on_event(&evt)) {
			dirty = true;
		}
	}
}

static void dispatch_button(enum watch_button_id btn, enum watch_input_type type)
{
	struct watch_input_msg msg = {
		.button = btn,
		.type = type,
		.stuck_mask = 0U,
	};

	if (sim_night_sleep) {
		sim_night_sleep = false;
		switch_app(0U);
		if (btn == WATCH_BTN_SW2_TOP_LEFT && type == WATCH_INPUT_LONG_PRESS) {
			feedback_mgr_trigger_backlight_5s();
		}
		dirty = true;
		return;
	}

	/* Give ephemeral notification popup first refusal on input (mirrors app_mgr.c) */
	if (notif_popup_on_input(&msg)) {
		dirty = true;
		return;
	}

	/* Pressing any physical button silences an active "Find My Watch" alarm */
	if (type == WATCH_INPUT_SHORT_PRESS && feedback_mgr_is_finding_watch()) {
		feedback_mgr_stop_find_my_watch();
		dirty = true;
		return;
	}

	/* Give active screen/popup first refusal on input (mirrors app_mgr.c) */
	if (cur_app != NULL && cur_app->on_input != NULL) {
		if (cur_app->on_input(&msg)) {
			dirty = true;
			return;
		}
	}

	/* Global fallbacks when unhandled by active screen */
	if (btn == WATCH_BTN_SW2_TOP_LEFT && type == WATCH_INPUT_LONG_PRESS) {
		feedback_mgr_click();
		feedback_mgr_trigger_backlight_5s();
		dirty = true;
		return;
	}
	if (btn == WATCH_BTN_SW4_BOTTOM_RIGHT && type == WATCH_INPUT_SHORT_PRESS) {
		switch_app(cur_app_idx + 1U);
		feedback_mgr_click();
		return;
	}
}

static enum watch_power_state current_pwr_state(void)
{
	struct watch_power_msg pwr;

	power_mgr_get_snapshot(&pwr);
	return pwr.vbus_present ? WATCH_POWER_USB_DOCKED : WATCH_POWER_ACTIVE;
}

/* Headless screenshot mode: renders all registered screens to `<dir>/<name>.bmp` */
static int run_headless_snap(const char *out_dir)
{
	(void)mkdir(out_dir, 0755);
	sim_mocks_init();
	(void)lpm013m126a_init();

	size_t n = sim_get_app_count();

	for (size_t i = 0U; i < n; i++) {
		switch_app(i);
		int frames = (cur_app->active_tick_ms > 0U) ? 8 : 1;

		for (int f = 0; f < frames; f++) {
			if (cur_app->on_render != NULL) {
				cur_app->on_render(current_pwr_state());
			}
		}

		char safe_name[64];
		size_t j = 0U;

		for (const char *p = cur_app->name; *p != '\0' && j < sizeof(safe_name) - 1U; p++) {
			char c = *p;

			if (c >= 'A' && c <= 'Z') {
				c = (char)(c - 'A' + 'a');
			}
			safe_name[j++] = (c == ' ') ? '_' : c;
		}
		safe_name[j] = '\0';

		char path[256];

		snprintf(path, sizeof(path), "%s/%02u_%s.bmp",
			 out_dir, (unsigned int)i, safe_name);
		if (sim_fb_save_bmp(path, 3, false) == 0) {
			printf("[SIM] Saved %s\n", path);
		} else {
			fprintf(stderr, "[SIM][ERR] Failed to write %s\n", path);
			return 1;
		}

		if (i == 0U && cur_app->on_render != NULL) {
			sim_mocks_toggle_usb();
			cur_app->on_render(current_pwr_state());
			snprintf(path, sizeof(path), "%s/00_clock_usb.bmp", out_dir);
			if (sim_fb_save_bmp(path, 3, false) == 0) {
				printf("[SIM] Saved %s\n", path);
			}
			sim_mocks_toggle_usb();

			/* Tap SW_1 Top-Right to trigger 10s sub-second (SS.T) readout */
			dispatch_button(WATCH_BTN_SW1_TOP_RIGHT, WATCH_INPUT_SHORT_PRESS);
			cur_app->on_render(current_pwr_state());
			snprintf(path, sizeof(path), "%s/00_clock_subsec.bmp", out_dir);
			if (sim_fb_save_bmp(path, 3, false) == 0) {
				printf("[SIM] Saved %s\n", path);
			}

			/* Hold SW_2 Top-Left to trigger 5s backlight + LED2 time popup circle */
			feedback_mgr_trigger_backlight_5s();
			cur_app->on_render(current_pwr_state());
			ui_draw_backlight_time_popup();
			snprintf(path, sizeof(path), "%s/00_clock_backlight.bmp", out_dir);
			if (sim_fb_save_bmp(path, 3, true) == 0) {
				printf("[SIM] Saved %s\n", path);
			}
			feedback_mgr_backlight_off();
		}

		if (strcmp(cur_app->name, "Weather") == 0 &&
		    cur_app->on_input != NULL && cur_app->on_render != NULL) {
			/* Press SW_1 Top-Right to toggle to 60-min forecast summary */
			dispatch_button(WATCH_BTN_SW1_TOP_RIGHT, WATCH_INPUT_SHORT_PRESS);
			cur_app->on_render(current_pwr_state());
			snprintf(path, sizeof(path), "%s/01_weather_60m.bmp", out_dir);
			if (sim_fb_save_bmp(path, 3, false) == 0) {
				printf("[SIM] Saved %s\n", path);
			}
			/* Toggle back to 48h summary */
			dispatch_button(WATCH_BTN_SW1_TOP_RIGHT, WATCH_INPUT_SHORT_PRESS);

			/* Press SW_3 Bottom-Left to switch vertically to Dark Rain Radar mode */
			dispatch_button(WATCH_BTN_SW3_BOTTOM_LEFT, WATCH_INPUT_SHORT_PRESS);
			cur_app->on_render(current_pwr_state());
			snprintf(path, sizeof(path), "%s/01_weather_radar.bmp", out_dir);
			if (sim_fb_save_bmp(path, 3, false) == 0) {
				printf("[SIM] Saved %s\n", path);
			}
			/* Press SW_1 Top-Right on Rain Radar to request fresh data + show spinner & white next-block bar */
			dispatch_button(WATCH_BTN_SW1_TOP_RIGHT, WATCH_INPUT_SHORT_PRESS);
			sim_mocks_preview_radar_sync(56U);
			cur_app->on_render(current_pwr_state());
			snprintf(path, sizeof(path), "%s/01_weather_radar_sync.bmp", out_dir);
			if (sim_fb_save_bmp(path, 3, false) == 0) {
				printf("[SIM] Saved %s\n", path);
			}
			sim_mocks_finish_radar_sync();
			/* Flip back to Stats mode */
			dispatch_button(WATCH_BTN_SW2_TOP_LEFT, WATCH_INPUT_SHORT_PRESS);
		}

		if (strcmp(cur_app->name, "Sports") == 0 &&
		    cur_app->on_input != NULL && cur_app->on_render != NULL) {
			size_t sports_idx = cur_app_idx;
			size_t init_hist_cnt = sports_mgr_get_history_count();

			/* 0. Recent Sessions flow: left button -> browse -> SW_1 select -> SW_1 inspect -> SW_4 -> SW_4 */
			dispatch_button(WATCH_BTN_SW3_BOTTOM_LEFT, WATCH_INPUT_SHORT_PRESS);
			cur_app->on_render(current_pwr_state());
			snprintf(path, sizeof(path), "%s/03_sports_history.bmp", out_dir);
			if (sim_fb_save_bmp(path, 3, false) == 0) {
				printf("[SIM] Saved %s\n", path);
			}

			/* Toggle back to dashboard with SW_2, then back to Recent Sessions with SW_2 */
			dispatch_button(WATCH_BTN_SW2_TOP_LEFT, WATCH_INPUT_SHORT_PRESS);
			dispatch_button(WATCH_BTN_SW2_TOP_LEFT, WATCH_INPUT_SHORT_PRESS);

			/* Press SW_1 -> enter session selection mode */
			dispatch_button(WATCH_BTN_SW1_TOP_RIGHT, WATCH_INPUT_SHORT_PRESS);
			cur_app->on_render(current_pwr_state());
			snprintf(path, sizeof(path), "%s/03_sports_history_select.bmp", out_dir);
			if (sim_fb_save_bmp(path, 3, false) == 0) {
				printf("[SIM] Saved %s\n", path);
			}

			/* Press SW_1 -> inspect session #0 (Tempo Run) */
			dispatch_button(WATCH_BTN_SW1_TOP_RIGHT, WATCH_INPUT_SHORT_PRESS);
			cur_app->on_render(current_pwr_state());
			snprintf(path, sizeof(path), "%s/03_sports_history_detail.bmp", out_dir);
			if (sim_fb_save_bmp(path, 3, false) == 0) {
				printf("[SIM] Saved %s\n", path);
			}

			/* Press SW_4 -> exit inspection to selection mode, scroll down to HIIT, inspect */
			dispatch_button(WATCH_BTN_SW4_BOTTOM_RIGHT, WATCH_INPUT_SHORT_PRESS);
			if (cur_app_idx != sports_idx) {
				fprintf(stderr, "[SIM][ERR] SW_4 from inspection left Sports app\n");
				return 1;
			}
			dispatch_button(WATCH_BTN_SW3_BOTTOM_LEFT, WATCH_INPUT_SHORT_PRESS);
			dispatch_button(WATCH_BTN_SW1_TOP_RIGHT, WATCH_INPUT_SHORT_PRESS);
			cur_app->on_render(current_pwr_state());
			snprintf(path, sizeof(path), "%s/03_sports_history_detail_hiit.bmp", out_dir);
			if (sim_fb_save_bmp(path, 3, false) == 0) {
				printf("[SIM] Saved %s\n", path);
			}

			/* Press SW_4 -> back to selection, scroll down 3x to row 4 (No HR), snap scroll + detail */
			dispatch_button(WATCH_BTN_SW4_BOTTOM_RIGHT, WATCH_INPUT_SHORT_PRESS);
			dispatch_button(WATCH_BTN_SW3_BOTTOM_LEFT, WATCH_INPUT_SHORT_PRESS);
			dispatch_button(WATCH_BTN_SW3_BOTTOM_LEFT, WATCH_INPUT_SHORT_PRESS);
			dispatch_button(WATCH_BTN_SW3_BOTTOM_LEFT, WATCH_INPUT_SHORT_PRESS);
			cur_app->on_render(current_pwr_state());
			snprintf(path, sizeof(path), "%s/03_sports_history_select_scroll.bmp", out_dir);
			if (sim_fb_save_bmp(path, 3, false) == 0) {
				printf("[SIM] Saved %s\n", path);
			}
			dispatch_button(WATCH_BTN_SW1_TOP_RIGHT, WATCH_INPUT_SHORT_PRESS);
			cur_app->on_render(current_pwr_state());
			snprintf(path, sizeof(path), "%s/03_sports_history_detail_nohr.bmp", out_dir);
			if (sim_fb_save_bmp(path, 3, false) == 0) {
				printf("[SIM] Saved %s\n", path);
			}

			/* Press SW_4 (exit inspection -> select) then SW_4 again (exit select -> dashboard) */
			dispatch_button(WATCH_BTN_SW4_BOTTOM_RIGHT, WATCH_INPUT_SHORT_PRESS);
			dispatch_button(WATCH_BTN_SW4_BOTTOM_RIGHT, WATCH_INPUT_SHORT_PRESS);
			if (cur_app_idx != sports_idx) {
				fprintf(stderr, "[SIM][ERR] SW_4 from selection should return to Sports dashboard\n");
				return 1;
			}

			/* 1. Hold SW_3 on disconnected dashboard -> quick-connect saved HR spinner */
			dispatch_button(WATCH_BTN_SW3_BOTTOM_LEFT, WATCH_INPUT_LONG_PRESS);
			cur_app->on_render(current_pwr_state());
			snprintf(path, sizeof(path), "%s/03_sports_connecting_dash.bmp", out_dir);
			if (sim_fb_save_bmp(path, 3, false) == 0) {
				printf("[SIM] Saved %s\n", path);
			}
			sim_mocks_hr_force_disconnect();

			/* 2. Press START (SW_1) while HR disconnected -> CONNECTING HR popup */
			dispatch_button(WATCH_BTN_SW1_TOP_RIGHT, WATCH_INPUT_SHORT_PRESS);
			cur_app->on_render(current_pwr_state());
			snprintf(path, sizeof(path), "%s/03_sports_hr_connect.bmp", out_dir);
			if (sim_fb_save_bmp(path, 3, false) == 0) {
				printf("[SIM] Saved %s\n", path);
			}

			/* 3. Simulate connect timeout -> HR NOT FOUND (RETRY / START NO HR) */
			sim_mocks_hr_force_disconnect();
			cur_app->on_render(current_pwr_state());
			snprintf(path, sizeof(path), "%s/03_sports_hr_not_found.bmp", out_dir);
			if (sim_fb_save_bmp(path, 3, false) == 0) {
				printf("[SIM] Saved %s\n", path);
			}

			/* Select START NO HR (down + SW_1) -> starts workout without HR */
			dispatch_button(WATCH_BTN_SW3_BOTTOM_LEFT, WATCH_INPUT_SHORT_PRESS);
			dispatch_button(WATCH_BTN_SW1_TOP_RIGHT, WATCH_INPUT_SHORT_PRESS);
			if (sports_mgr_get_state() != SPORTS_SESSION_RUNNING) {
				fprintf(stderr, "[SIM][ERR] START NO HR did not start session\n");
				return 1;
			}
			sports_mgr_end_discard();

			/* 4. Connect Polar H9 (154 BPM, 87% battery), start session, snap running */
			sim_mocks_hr_force_connect_demo(154U, 87U);
			dispatch_button(WATCH_BTN_SW1_TOP_RIGHT, WATCH_INPUT_SHORT_PRESS);
			cur_app->on_render(current_pwr_state());
			snprintf(path, sizeof(path), "%s/03_sports_running.bmp", out_dir);
			if (sim_fb_save_bmp(path, 3, false) == 0) {
				printf("[SIM] Saved %s\n", path);
			}

			/* Short-press SW_1 -> clean PAUSED dashboard (CONT top-right, no popup) */
			dispatch_button(WATCH_BTN_SW1_TOP_RIGHT, WATCH_INPUT_SHORT_PRESS);
			if (sports_mgr_get_state() != SPORTS_SESSION_PAUSED) {
				fprintf(stderr, "[SIM][ERR] Expected PAUSED after SW_1 short press\n");
				return 1;
			}
			cur_app->on_render(current_pwr_state());
			snprintf(path, sizeof(path), "%s/03_sports_paused.bmp", out_dir);
			if (sim_fb_save_bmp(path, 3, false) == 0) {
				printf("[SIM] Saved %s\n", path);
			}

			/* Long-hold SW_1 -> PAUSED menu popup (CLOSE / SAVE / DISCARD) */
			dispatch_button(WATCH_BTN_SW1_TOP_RIGHT, WATCH_INPUT_LONG_PRESS);
			cur_app->on_render(current_pwr_state());
			snprintf(path, sizeof(path), "%s/03_sports_menu.bmp", out_dir);
			if (sim_fb_save_bmp(path, 3, false) == 0) {
				printf("[SIM] Saved %s\n", path);
			}

			/* Scroll down 2x to DISCARD, open Discard YES/NO popup */
			dispatch_button(WATCH_BTN_SW3_BOTTOM_LEFT, WATCH_INPUT_SHORT_PRESS);
			dispatch_button(WATCH_BTN_SW3_BOTTOM_LEFT, WATCH_INPUT_SHORT_PRESS);
			dispatch_button(WATCH_BTN_SW1_TOP_RIGHT, WATCH_INPUT_SHORT_PRESS);
			cur_app->on_render(current_pwr_state());
			snprintf(path, sizeof(path), "%s/03_sports_discard.bmp", out_dir);
			if (sim_fb_save_bmp(path, 3, false) == 0) {
				printf("[SIM] Saved %s\n", path);
			}

			/* Verify SW_4 closes Discard -> Pause menu -> paused dashboard (stays on Sports) */
			dispatch_button(WATCH_BTN_SW4_BOTTOM_RIGHT, WATCH_INPUT_SHORT_PRESS);
			dispatch_button(WATCH_BTN_SW4_BOTTOM_RIGHT, WATCH_INPUT_SHORT_PRESS);
			if (cur_app_idx != sports_idx ||
			    sports_mgr_get_state() != SPORTS_SESSION_PAUSED) {
				fprintf(stderr, "[SIM][ERR] SW_4 popup close failed\n");
				return 1;
			}

			/* Verify SW_1 short press resumes (CONT), then SW_1 long press auto-pauses & opens menu */
			dispatch_button(WATCH_BTN_SW1_TOP_RIGHT, WATCH_INPUT_SHORT_PRESS);
			if (sports_mgr_get_state() != SPORTS_SESSION_RUNNING) {
				fprintf(stderr, "[SIM][ERR] SW_1 short press did not resume\n");
				return 1;
			}
			sports_mgr_on_hr_sample(154U, true);
			sports_mgr_on_hr_sample(158U, true);
			dispatch_button(WATCH_BTN_SW1_TOP_RIGHT, WATCH_INPUT_LONG_PRESS);
			/* Verify CLOSE closes popup while keeping session PAUSED */
			dispatch_button(WATCH_BTN_SW1_TOP_RIGHT, WATCH_INPUT_SHORT_PRESS);
			if (sports_mgr_get_state() != SPORTS_SESSION_PAUSED) {
				fprintf(stderr, "[SIM][ERR] CLOSE should keep session PAUSED\n");
				return 1;
			}

			/* Re-open PAUSED menu, move down 1 -> SAVE, confirm to cleanly end session */
			dispatch_button(WATCH_BTN_SW1_TOP_RIGHT, WATCH_INPUT_LONG_PRESS);
			dispatch_button(WATCH_BTN_SW3_BOTTOM_LEFT, WATCH_INPUT_SHORT_PRESS);
			dispatch_button(WATCH_BTN_SW1_TOP_RIGHT, WATCH_INPUT_SHORT_PRESS);
			if (sports_mgr_get_state() != SPORTS_SESSION_IDLE) {
				fprintf(stderr, "[SIM][ERR] SAVE did not end session\n");
				return 1;
			}
			if (sports_mgr_get_history_count() != init_hist_cnt + 1U) {
				fprintf(stderr, "[SIM][ERR] SAVE did not prepend live session to history\n");
				return 1;
			}
			struct sports_history_entry newest;

			if (!sports_mgr_get_history_at(0U, &newest) || newest.avg_bpm != 156U) {
				fprintf(stderr, "[SIM][ERR] Saved live session stats mismatch (avg=%u)\n",
					(unsigned int)newest.avg_bpm);
				return 1;
			}
			sim_mocks_hr_force_disconnect();
		}

		if (strcmp(cur_app->name, "Tunes") == 0 &&
		    cur_app->on_input != NULL && cur_app->on_render != NULL) {
			/* Scroll down to SANDSTORM, press SW_1 to start playback, and snap */
			dispatch_button(WATCH_BTN_SW3_BOTTOM_LEFT, WATCH_INPUT_SHORT_PRESS);
			dispatch_button(WATCH_BTN_SW1_TOP_RIGHT, WATCH_INPUT_SHORT_PRESS);
			cur_app->on_render(current_pwr_state());
			snprintf(path, sizeof(path), "%s/02_tunes_playing.bmp", out_dir);
			if (sim_fb_save_bmp(path, 3, false) == 0) {
				printf("[SIM] Saved %s\n", path);
			}
		}

		if (strcmp(cur_app->name, "Settings") == 0 &&
		    cur_app->on_input != NULL && cur_app->on_render != NULL) {
			/* Clear saved sensor briefly so searching spinner view shows centered spinner */
			sim_mocks_hr_clear_saved();
			/* Scroll 1x down to HR SENSOR, open searching spinner view */
			dispatch_button(WATCH_BTN_SW3_BOTTOM_LEFT, WATCH_INPUT_SHORT_PRESS);
			dispatch_button(WATCH_BTN_SW1_TOP_RIGHT, WATCH_INPUT_SHORT_PRESS);
			cur_app->on_render(current_pwr_state());
			snprintf(path, sizeof(path), "%s/02_settings_hr_searching.bmp", out_dir);
			if (sim_fb_save_bmp(path, 3, false) == 0) {
				printf("[SIM] Saved %s\n", path);
			}

			/* Populate discovered Polar H9 sensors and snap scan list */
			sim_mocks_hr_populate_scan_now();
			cur_app->on_render(current_pwr_state());
			snprintf(path, sizeof(path), "%s/02_settings_hr_scan.bmp", out_dir);
			if (sim_fb_save_bmp(path, 3, false) == 0) {
				printf("[SIM] Saved %s\n", path);
			}

			/* Connect Polar H9 and snap connected submenu + Settings battery badge */
			sim_mocks_hr_force_connect_demo(72U, 87U);
			cur_app->on_render(current_pwr_state());
			snprintf(path, sizeof(path), "%s/02_settings_hr_connected.bmp", out_dir);
			if (sim_fb_save_bmp(path, 3, false) == 0) {
				printf("[SIM] Saved %s\n", path);
			}
			dispatch_button(WATCH_BTN_SW4_BOTTOM_RIGHT, WATCH_INPUT_SHORT_PRESS);
			cur_app->on_render(current_pwr_state());
			snprintf(path, sizeof(path), "%s/02_settings_hr_row.bmp", out_dir);
			if (sim_fb_save_bmp(path, 3, false) == 0) {
				printf("[SIM] Saved %s\n", path);
			}
			sim_mocks_hr_force_disconnect();

			/* Scroll 4x down from HR SENSOR (idx 1) to TZ (idx 5), open TIMEZONE modal */
			for (int k = 0; k < 4; k++) {
				dispatch_button(WATCH_BTN_SW3_BOTTOM_LEFT, WATCH_INPUT_SHORT_PRESS);
			}
			dispatch_button(WATCH_BTN_SW1_TOP_RIGHT, WATCH_INPUT_SHORT_PRESS);
			dispatch_button(WATCH_BTN_SW2_TOP_LEFT, WATCH_INPUT_SHORT_PRESS);
			dispatch_button(WATCH_BTN_SW2_TOP_LEFT, WATCH_INPUT_SHORT_PRESS);
			cur_app->on_render(current_pwr_state());
			snprintf(path, sizeof(path), "%s/02_settings_tz.bmp", out_dir);
			if (sim_fb_save_bmp(path, 3, false) == 0) {
				printf("[SIM] Saved %s\n", path);
			}
			/* Confirm TZ, scroll 1x down to POWER OFF, snap list + open YES/NO popup */
			dispatch_button(WATCH_BTN_SW1_TOP_RIGHT, WATCH_INPUT_SHORT_PRESS);
			dispatch_button(WATCH_BTN_SW3_BOTTOM_LEFT, WATCH_INPUT_SHORT_PRESS);
			cur_app->on_render(current_pwr_state());
			snprintf(path, sizeof(path), "%s/02_settings_bottom.bmp", out_dir);
			if (sim_fb_save_bmp(path, 3, false) == 0) {
				printf("[SIM] Saved %s\n", path);
			}
			dispatch_button(WATCH_BTN_SW1_TOP_RIGHT, WATCH_INPUT_SHORT_PRESS);
			cur_app->on_render(current_pwr_state());
			snprintf(path, sizeof(path), "%s/02_settings_pwroff.bmp", out_dir);
			if (sim_fb_save_bmp(path, 3, false) == 0) {
				printf("[SIM] Saved %s\n", path);
			}
		}

		if (strcmp(cur_app->name, "Sensors") == 0 &&
		    cur_app->on_input != NULL && cur_app->on_render != NULL) {
			/* Scroll down to Mode 1 (Temp/RH Graphs) and snapshot */
			dispatch_button(WATCH_BTN_SW3_BOTTOM_LEFT, WATCH_INPUT_SHORT_PRESS);
			cur_app->on_render(current_pwr_state());
			snprintf(path, sizeof(path), "%s/03_sensors_env.bmp", out_dir);
			if (sim_fb_save_bmp(path, 3, false) == 0) {
				printf("[SIM] Saved %s\n", path);
			}
			/* Cycle X-axis span to 24H via Top-Right SW_1 and snapshot */
			dispatch_button(WATCH_BTN_SW1_TOP_RIGHT, WATCH_INPUT_SHORT_PRESS);
			dispatch_button(WATCH_BTN_SW1_TOP_RIGHT, WATCH_INPUT_SHORT_PRESS);
			cur_app->on_render(current_pwr_state());
			snprintf(path, sizeof(path), "%s/03_sensors_env_24h.bmp", out_dir);
			if (sim_fb_save_bmp(path, 3, false) == 0) {
				printf("[SIM] Saved %s\n", path);
			}
			/* Scroll down to Mode 2 (Power / Batt SoH) and snapshot */
			dispatch_button(WATCH_BTN_SW3_BOTTOM_LEFT, WATCH_INPUT_SHORT_PRESS);
			cur_app->on_render(current_pwr_state());
			snprintf(path, sizeof(path), "%s/03_sensors_pwr.bmp", out_dir);
			if (sim_fb_save_bmp(path, 3, false) == 0) {
				printf("[SIM] Saved %s\n", path);
			}
			/* Scroll down to Mode 3 (BLE Link Stats & RSSI Chart) and snapshot connected */
			dispatch_button(WATCH_BTN_SW3_BOTTOM_LEFT, WATCH_INPUT_SHORT_PRESS);
			sim_mocks_toggle_ble_connected();
			cur_app->on_render(current_pwr_state());
			snprintf(path, sizeof(path), "%s/03_sensors_ble.bmp", out_dir);
			if (sim_fb_save_bmp(path, 3, false) == 0) {
				printf("[SIM] Saved %s\n", path);
			}
			sim_mocks_toggle_ble_connected();
			/* Scroll down to Mode 4 (LED / RGB Debug), focus COLOUR then BRIGHTNESS */
			dispatch_button(WATCH_BTN_SW3_BOTTOM_LEFT, WATCH_INPUT_SHORT_PRESS);
			dispatch_button(WATCH_BTN_SW1_TOP_RIGHT, WATCH_INPUT_SHORT_PRESS);
			cur_app->on_render(current_pwr_state());
			snprintf(path, sizeof(path), "%s/03_sensors_led.bmp", out_dir);
			if (sim_fb_save_bmp(path, 3, false) == 0) {
				printf("[SIM] Saved %s\n", path);
			}
			dispatch_button(WATCH_BTN_SW1_TOP_RIGHT, WATCH_INPUT_SHORT_PRESS);
			dispatch_button(WATCH_BTN_SW2_TOP_LEFT, WATCH_INPUT_SHORT_PRESS);
			dispatch_button(WATCH_BTN_SW2_TOP_LEFT, WATCH_INPUT_SHORT_PRESS);
			cur_app->on_render(current_pwr_state());
			snprintf(path, sizeof(path), "%s/03_sensors_led_bri.bmp", out_dir);
			if (sim_fb_save_bmp(path, 3, false) == 0) {
				printf("[SIM] Saved %s\n", path);
			}
			/* Unfocus back to PAGE mode and scroll down to Mode 5 (Buzzer Tuner) */
			dispatch_button(WATCH_BTN_SW1_TOP_RIGHT, WATCH_INPUT_SHORT_PRESS);
			dispatch_button(WATCH_BTN_SW3_BOTTOM_LEFT, WATCH_INPUT_SHORT_PRESS);
			dispatch_button(WATCH_BTN_SW1_TOP_RIGHT, WATCH_INPUT_SHORT_PRESS);
			dispatch_button(WATCH_BTN_SW2_TOP_LEFT, WATCH_INPUT_SHORT_PRESS);
			dispatch_button(WATCH_BTN_SW2_TOP_LEFT, WATCH_INPUT_SHORT_PRESS);
			cur_app->on_render(current_pwr_state());
			snprintf(path, sizeof(path), "%s/03_sensors_buzzer.bmp", out_dir);
			if (sim_fb_save_bmp(path, 3, false) == 0) {
				printf("[SIM] Saved %s\n", path);
			}
			/* Stop buzzer with SW_1 and scroll down to Mode 6 (Compass) */
			dispatch_button(WATCH_BTN_SW1_TOP_RIGHT, WATCH_INPUT_SHORT_PRESS);
			dispatch_button(WATCH_BTN_SW3_BOTTOM_LEFT, WATCH_INPUT_SHORT_PRESS);
			cur_app->on_render(current_pwr_state());
			snprintf(path, sizeof(path), "%s/03_sensors_compass.bmp", out_dir);
			if (sim_fb_save_bmp(path, 3, false) == 0) {
				printf("[SIM] Saved %s\n", path);
			}
			/* Scroll down to Mode 7 (System Info) */
			dispatch_button(WATCH_BTN_SW3_BOTTOM_LEFT, WATCH_INPUT_SHORT_PRESS);
			cur_app->on_render(current_pwr_state());
			snprintf(path, sizeof(path), "%s/03_sensors_sys.bmp", out_dir);
			if (sim_fb_save_bmp(path, 3, false) == 0) {
				printf("[SIM] Saved %s\n", path);
			}
		}
	}

	/* Render full-screen ephemeral notification popup with muted speaker in status bar */
	feedback_mgr_toggle_sound();
	notif_popup_show_wire(
		"1:Phone Call|Alice Smith|"
		"Hey! Are we still meeting at the lab at 15:30 to test the new watch "
		"notifications, check the BMM150 compass calibration, and verify the "
		"LED2 backlight time popup?");
	notif_popup_render();
	{
		char path[256];

		snprintf(path, sizeof(path), "%s/05_notif_popup.bmp", out_dir);
		if (sim_fb_save_bmp(path, 3, false) == 0) {
			printf("[SIM] Saved %s\n", path);
		}
	}
	notif_popup_dismiss();
	feedback_mgr_toggle_sound();

	/* Render Night Deep Sleep Moon Screen: simple fallback + 12-chunk MON dithered moon */
	{
		char path[256];

		night_moon_view_clear();
		night_moon_view_render();
		snprintf(path, sizeof(path), "%s/06_night_moon_fallback.bmp", out_dir);
		if (sim_fb_save_bmp(path, 3, false) == 0) {
			printf("[SIM] Saved %s\n", path);
		}

		if (!sim_seed_demo_dithered_moon()) {
			fprintf(stderr, "[SIM][ERR] 12-chunk MON moon reassembly failed\n");
			return 1;
		}
		night_moon_view_render();
		snprintf(path, sizeof(path), "%s/06_night_moon_dithered.bmp", out_dir);
		if (sim_fb_save_bmp(path, 3, false) == 0) {
			printf("[SIM] Saved %s\n", path);
		}
	}
	return 0;
}

static const SDL_Rect btn_rects[4] = {
	[WATCH_BTN_SW1_TOP_RIGHT]    = { WIN_W - BEZEL_PAD_X + 8, BEZEL_PAD_Y + 40,  42, 68 },
	[WATCH_BTN_SW2_TOP_LEFT]     = { 8,                       BEZEL_PAD_Y + 40,  42, 68 },
	[WATCH_BTN_SW3_BOTTOM_LEFT]  = { 8,                       WIN_H - BEZEL_PAD_Y - 108, 42, 68 },
	[WATCH_BTN_SW4_BOTTOM_RIGHT] = { WIN_W - BEZEL_PAD_X + 8, WIN_H - BEZEL_PAD_Y - 108, 42, 68 },
};

static const SDL_Rect speaker_rect = {
	WIN_W - BEZEL_PAD_X + 8, (WIN_H / 2) - 21, 42, 42
};

static bool hit_test_rect(const SDL_Rect *r, int mx, int my)
{
	return (mx >= r->x && mx < (r->x + r->w) && my >= r->y && my < (r->y + r->h));
}

static void draw_speaker_icon(SDL_Renderer *ren, bool muted, bool active, int64_t now_ms)
{
	float pulse = active ? (0.5f + 0.5f * sinf((float)now_ms * 0.018f)) : 0.0f;

	/* Expanding pulsating glow ring behind button whenever sound is playing */
	if (active) {
		int pad = 2 + (int)(pulse * 3.5f);
		SDL_Rect ring = {
			speaker_rect.x - pad, speaker_rect.y - pad,
			speaker_rect.w + 2 * pad, speaker_rect.h + 2 * pad
		};
		Uint8 gr = muted ? (Uint8)(140 + (int)(pulse * 90.0f)) : (Uint8)(40 + (int)(pulse * 40.0f));
		Uint8 gg = muted ? (Uint8)(125 + (int)(pulse * 75.0f)) : (Uint8)(180 + (int)(pulse * 75.0f));
		Uint8 gb = muted ? (Uint8)(60  + (int)(pulse * 40.0f)) : (Uint8)(210 + (int)(pulse * 45.0f));

		SDL_SetRenderDrawColor(ren, gr, gg, gb, 255);
		SDL_RenderDrawRect(ren, &ring);
	}

	/* Button background */
	if (muted) {
		int boost = active ? (int)(pulse * 38.0f) : 0;

		SDL_SetRenderDrawColor(ren, (Uint8)(58 + boost), (Uint8)(60 + boost), 68, 255);
	} else {
		int boost = active ? (int)(pulse * 48.0f) : 0;

		SDL_SetRenderDrawColor(ren, 42, (Uint8)(105 + boost), (Uint8)(125 + boost), 255);
	}
	SDL_RenderFillRect(ren, &speaker_rect);

	/* Crisp 1px border */
	SDL_SetRenderDrawColor(ren, muted ? 108 : 110, muted ? 114 : 210, muted ? 126 : 230, 255);
	SDL_RenderDrawRect(ren, &speaker_rect);

	/* Speaker body + flare cone (centered-left inside 42x42 box) */
	int cx = speaker_rect.x + 11;
	int cy = speaker_rect.y + 21;

	SDL_SetRenderDrawColor(ren, 232, 238, 245, 255);
	SDL_Rect body = { cx, cy - 4, 5, 9 };

	SDL_RenderFillRect(ren, &body);
	for (int dx = 0; dx < 7; dx++) {
		int half_h = 4 + dx;

		SDL_RenderDrawLine(ren, cx + 5 + dx, cy - half_h, cx + 5 + dx, cy + half_h);
	}

	if (muted) {
		/* Red mute 'X' on right side */
		int xx = cx + 15;

		SDL_SetRenderDrawColor(ren, 235, 82, 82, 255);
		for (int t = -1; t <= 0; t++) {
			SDL_RenderDrawLine(ren, xx, cy - 5 + t, xx + 8, cy + 5 + t);
			SDL_RenderDrawLine(ren, xx + 8, cy - 5 + t, xx, cy + 5 + t);
		}
	} else {
		/* Sound wave bars (pulsing brighter & taller when active) */
		int wx = cx + 15;
		int h1 = active ? (5 + (int)(pulse * 3.0f)) : 4;
		int h2 = active ? (9 + (int)(pulse * 4.0f)) : 8;

		SDL_SetRenderDrawColor(ren, active ? 130 : 175, active ? 255 : 225,
				       active ? 225 : 240, 255);
		SDL_Rect w1 = { wx, cy - h1, 2, 2 * h1 + 1 };
		SDL_Rect w2 = { wx + 4, cy - h2, 2, 2 * h2 + 1 };

		SDL_RenderFillRect(ren, &w1);
		SDL_RenderFillRect(ren, &w2);
	}
}

static int hit_test_bezel_btn(int mx, int my)
{
	for (int i = 0; i < 4; i++) {
		if (hit_test_rect(&btn_rects[i], mx, my)) {
			return i;
		}
	}
	return -1;
}

int main(int argc, char **argv)
{
	if (argc >= 2 && (strcmp(argv[1], "--snap") == 0 || strcmp(argv[1], "-s") == 0)) {
		const char *dir = (argc >= 3) ? argv[2] : "out";

		return run_headless_snap(dir);
	}

	sim_mocks_init();
	(void)lpm013m126a_init();
	(void)sim_seed_demo_dithered_moon();
	switch_app(0U);

	if (SDL_Init(SDL_INIT_VIDEO) != 0) {
		fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
		return 1;
	}
	sim_audio_init();
	feedback_mgr_play_morning_mood();

	SDL_Window *win = SDL_CreateWindow(
		"SmartWatch rev13 Simulator (Q=TL/Hold:5sBL  E=TR  A=BL  D=Next  U=USB  C=BLE)",
		SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
		WIN_W, WIN_H, SDL_WINDOW_SHOWN);

	if (win == NULL) {
		fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
		SDL_Quit();
		return 1;
	}

	SDL_Renderer *ren = SDL_CreateRenderer(
		win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
	if (ren == NULL) {
		ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
	}

	SDL_Texture *tex = SDL_CreateTexture(
		ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING,
		(int)LPM_WIDTH, (int)LPM_HEIGHT);

	printf("\n=== SmartWatch rev13 Desktop UI Simulator ===\n");
	printf("  Q (tap/hold)      : Top-Left  SW_2 (Settings Up / Hold=5s BL / Picker +)\n");
	printf("  E                 : Top-Right SW_1 (Settings Toggle / Picker OK / Cube Mag Toggle)\n");
	printf("  A (tap/hold)      : Bot-Left  SW_3 (Settings Down / Picker - / Cube Center)\n");
	printf("  D                 : Bot-Right SW_4 (Cycle Screen / Picker OK)\n");
	printf("  U=USB  C=BLE Conn  H=HR Polar H9  -/==HR BPM  [ / ]=Battery%%  G=Charger  T=+1min  W=BMI Evt  L=Light  M=Tune  S=Mute  Space=Spin  P=Snap\n\n");

	uint32_t argb[LPM_WIDTH * LPM_HEIGHT];
	bool btn_down[4] = { false };
	bool btn_long_sent[4] = { false };
	int64_t btn_down_ms[4] = { 0 };
	int64_t btn_next_repeat_ms[4] = { 0 };
	int mouse_btn_held = -1;
	bool lcd_dragging = false;
	bool prev_bl_state = false;
	bool prev_notif_state = false;
	bool prev_hr_conn = false;
	bool prev_hr_beat = false;
	int64_t last_render_ms = 0;
	bool running = true;

	while (running) {
		SDL_Event ev;

		while (SDL_PollEvent(&ev)) {
			if (ev.type == SDL_QUIT) {
				running = false;
			} else if (ev.type == SDL_KEYDOWN && !ev.key.repeat) {
				int b = -1;

				switch (ev.key.keysym.sym) {
				case SDLK_ESCAPE: running = false; break;
				case SDLK_e: b = WATCH_BTN_SW1_TOP_RIGHT; break;
				case SDLK_q: b = WATCH_BTN_SW2_TOP_LEFT; break;
				case SDLK_a: b = WATCH_BTN_SW3_BOTTOM_LEFT; break;
				case SDLK_d: b = WATCH_BTN_SW4_BOTTOM_RIGHT; break;
				case SDLK_u: sim_mocks_toggle_usb(); break;
				case SDLK_c: sim_mocks_toggle_ble_connected(); break;
				case SDLK_h: sim_mocks_toggle_hr_connected(); break;
				case SDLK_MINUS: sim_mocks_adjust_hr_bpm(-10); break;
				case SDLK_EQUALS: sim_mocks_adjust_hr_bpm(10); break;
				case SDLK_LEFTBRACKET: sim_mocks_adjust_soc(-5); break;
				case SDLK_RIGHTBRACKET: sim_mocks_adjust_soc(5); break;
				case SDLK_g: sim_mocks_cycle_chg_state(); break;
				case SDLK_t: sim_mocks_advance_minute(); break;
				case SDLK_w: sim_mocks_inject_bmi_event(); break;
				case SDLK_l: feedback_mgr_trigger_backlight_5s(); dirty = true; break;
				case SDLK_m: feedback_mgr_play_morning_mood(); break;
				case SDLK_n: sim_night_sleep = !sim_night_sleep; dirty = true; break;
				case SDLK_s: sim_audio_toggle_mute(); break;
				case SDLK_SPACE: sim_mocks_toggle_cube_autospin(); break;
				case SDLK_p:
					if (sim_fb_save_bmp("snapshot.bmp", 3,
							    feedback_mgr_is_backlight_on()) == 0) {
						printf("[SIM] Saved snapshot.bmp\n");
					}
					break;
				default: break;
				}
				if (b >= 0 && !btn_down[b]) {
					btn_down[b] = true;
					btn_long_sent[b] = false;
					btn_down_ms[b] = k_uptime_get();
				}
			} else if (ev.type == SDL_KEYUP) {
				int b = -1;

				switch (ev.key.keysym.sym) {
				case SDLK_e: b = WATCH_BTN_SW1_TOP_RIGHT; break;
				case SDLK_q: b = WATCH_BTN_SW2_TOP_LEFT; break;
				case SDLK_a: b = WATCH_BTN_SW3_BOTTOM_LEFT; break;
				case SDLK_d: b = WATCH_BTN_SW4_BOTTOM_RIGHT; break;
				default: break;
				}
				if (b >= 0 && btn_down[b]) {
					btn_down[b] = false;
					if (!btn_long_sent[b]) {
						dispatch_button((enum watch_button_id)b,
								WATCH_INPUT_SHORT_PRESS);
					}
					btn_long_sent[b] = false;
				}
			} else if (ev.type == SDL_MOUSEBUTTONDOWN && ev.button.button == SDL_BUTTON_LEFT) {
				int hit = hit_test_bezel_btn(ev.button.x, ev.button.y);

				if (hit_test_rect(&speaker_rect, ev.button.x, ev.button.y)) {
					sim_audio_toggle_mute();
				} else if (hit >= 0) {
					mouse_btn_held = hit;
					btn_down[hit] = true;
					btn_long_sent[hit] = false;
					btn_down_ms[hit] = k_uptime_get();
				} else {
					lcd_dragging = true;
					sim_mocks_set_cube_drag_gyro(0.0f, 0.0f, 0.0f, true);
				}
			} else if (ev.type == SDL_MOUSEBUTTONUP && ev.button.button == SDL_BUTTON_LEFT) {
				if (mouse_btn_held >= 0) {
					int b = mouse_btn_held;

					mouse_btn_held = -1;
					btn_down[b] = false;
					if (!btn_long_sent[b]) {
						dispatch_button((enum watch_button_id)b,
								WATCH_INPUT_SHORT_PRESS);
					}
					btn_long_sent[b] = false;
				}
				if (lcd_dragging) {
					lcd_dragging = false;
					sim_mocks_set_cube_drag_gyro(0.0f, 0.0f, 0.0f, false);
				}
			} else if (ev.type == SDL_MOUSEMOTION && lcd_dragging) {
				sim_mocks_set_cube_drag_gyro(
					(float)ev.motion.yrel * 0.18f,
					(float)ev.motion.xrel * 0.18f,
					0.0f, true);
			}
		}

		/* Check 600 ms long-hold + 110 ms auto-repeat (matches input_mgr.c!) */
		int64_t now_ms = k_uptime_get();

		for (int i = 0; i < 4; i++) {
			if (btn_down[i] && !btn_long_sent[i] && (now_ms - btn_down_ms[i]) >= 600LL) {
				btn_long_sent[i] = true;
				btn_next_repeat_ms[i] = now_ms + 110LL;
				dispatch_button((enum watch_button_id)i, WATCH_INPUT_LONG_PRESS);
			} else if (btn_down[i] && btn_long_sent[i] &&
				   now_ms >= btn_next_repeat_ms[i]) {
				btn_next_repeat_ms[i] = now_ms + 110LL;
				dispatch_button((enum watch_button_id)i, WATCH_INPUT_REPEAT);
			}
		}

		sim_mocks_tick();

		bool bl_on = feedback_mgr_is_backlight_on();
		bool notif_on = notif_popup_is_active();
		struct watch_hr_msg sim_hr;

		hr_mgr_get_snapshot(&sim_hr);
		bool hr_conn = (sim_hr.state == WATCH_HR_STATE_CONNECTED);
		bool hr_beat = hr_mgr_get_heart_flash_phase(NULL);

		if (bl_on != prev_bl_state || notif_on != prev_notif_state ||
		    hr_conn != prev_hr_conn || hr_beat != prev_hr_beat) {
			prev_bl_state = bl_on;
			prev_notif_state = notif_on;
			prev_hr_conn = hr_conn;
			prev_hr_beat = hr_beat;
			dirty = true;
		}

		struct watch_power_msg sim_pwr;

		power_mgr_get_snapshot(&sim_pwr);
		bool sim_charging = sim_pwr.vbus_present &&
				    (sim_pwr.chg_state == WATCH_CHG_TRICKLE ||
				     sim_pwr.chg_state == WATCH_CHG_CC ||
				     sim_pwr.chg_state == WATCH_CHG_CV);
		uint32_t target_tick_ms = (cur_app != NULL && cur_app->active_tick_ms > 0U)
			? cur_app->active_tick_ms
			: 0U;

		if (notif_popup_needs_anim() && (target_tick_ms == 0U || target_tick_ms > 42U)) {
			target_tick_ms = 42U;
		}
		if (cur_app != NULL && strcmp(cur_app->name, "Media") == 0 &&
		    media_app_needs_anim() && (target_tick_ms == 0U || target_tick_ms > 42U)) {
			target_tick_ms = 42U;
		}
		if ((weather_app_needs_anim() || settings_app_needs_anim() ||
		     (cur_app != NULL && strcmp(cur_app->name, "Sports") == 0 &&
		      sports_app_needs_anim())) &&
		    (target_tick_ms == 0U || target_tick_ms > 125U)) {
			target_tick_ms = 125U;
		}
		if (cur_app != NULL && strcmp(cur_app->name, "Sports") == 0 &&
		    sports_app_needs_1hz_tick() &&
		    (target_tick_ms == 0U || target_tick_ms > 1000U)) {
			target_tick_ms = 1000U;
		}
		if (sim_charging && (target_tick_ms == 0U || target_tick_ms > 75U)) {
			target_tick_ms = 75U;
		}
		bool due = (target_tick_ms > 0U) &&
			   ((now_ms - last_render_ms) >= (int64_t)target_tick_ms);

		if ((due || dirty) && cur_app != NULL && cur_app->on_render != NULL) {
			if (notif_on) {
				notif_popup_render();
			} else if (sim_night_sleep) {
				night_moon_view_render();
			} else {
				cur_app->on_render(current_pwr_state());
			}
			ui_draw_backlight_time_popup();
			sim_fb_to_argb8888(argb, bl_on);
			SDL_UpdateTexture(tex, NULL, argb, (int)LPM_WIDTH * 4);
			last_render_ms = now_ms;
			dirty = false;
		}

		SDL_SetRenderDrawColor(ren, 26, 30, 36, 255);
		SDL_RenderClear(ren);

		SDL_Rect glow_rect = {
			BEZEL_PAD_X - 8, BEZEL_PAD_Y - 8,
			LCD_PX_W + 16, LCD_PX_H + 16
		};

		if (bl_on) {
			SDL_SetRenderDrawColor(ren, 175, 225, 255, 255);
		} else {
			SDL_SetRenderDrawColor(ren, 52, 58, 68, 255);
		}
		SDL_RenderFillRect(ren, &glow_rect);

		for (int i = 0; i < 4; i++) {
			if (btn_down[i]) {
				SDL_SetRenderDrawColor(ren, 90, 200, 255, 255);
			} else {
				SDL_SetRenderDrawColor(ren, 74, 82, 96, 255);
			}
			SDL_RenderFillRect(ren, &btn_rects[i]);
		}

		draw_speaker_icon(ren, sim_audio_is_muted(), sim_audio_is_active(), now_ms);

		SDL_Rect dst_lcd = { BEZEL_PAD_X, BEZEL_PAD_Y, LCD_PX_W, LCD_PX_H };

		SDL_RenderCopy(ren, tex, NULL, &dst_lcd);
		SDL_RenderPresent(ren);

		SDL_Delay(16);
	}

	sim_audio_shutdown();
	SDL_DestroyTexture(tex);
	SDL_DestroyRenderer(ren);
	SDL_DestroyWindow(win);
	SDL_Quit();
	return 0;
}
