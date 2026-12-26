/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Unified `ui_app` Thread: Zephyr SMF Power Machine + Iterable Screen Dispatcher
 *
 * Power States (`CONFIG_SMF=y`):
 *   - WATCHFACE_IDLE : Battery saver (Clock Face 1/min redraw, 0% idle CPU, low-power BLE/IMU)
 *   - ACTIVE         : Interactive user session on battery (auto-returns to IDLE on timeout)
 *   - USB_DOCKED     : VBUS=1 (unconstrained power, never times out, 4 Hz fuel gauge, fast BLE)
 *   - NIGHT_SLEEP    : Quiet-hours battery sleep (Moon screen, BMI270 suspended, slow night BLE)
 *
 * Global Physical Controls (viewing watch face on B.Cu):
 *   - SW_4 (Bottom-Right) short press : Cycles registered watch_app screens
 *   - SW_2 (Top-Left) ~600ms hold     : Triggers 5-second cutout LED backlight
 */

#include "app_mgr/app_mgr.h"
#include "app_mgr/watch_app.h"
#include "hal/lpm013m126a.h"
#include "managers/ble_mgr.h"
#include "managers/feedback_mgr.h"
#include "managers/hr_mgr.h"
#include "managers/power_mgr.h"
#include "managers/sensor_mgr.h"
#include "managers/sports_mgr.h"
#include "ui/night_moon_view.h"
#include "ui/notif_popup.h"
#include "ui/status_bar.h"
#include "watch_apps/media_app.h"
#include "watch_apps/settings_app.h"
#include "watch_apps/sports_app.h"
#include "watch_apps/weather_app.h"

#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/smf.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/util.h>
#include <zephyr/zbus/zbus.h>

#define UI_THREAD_STACK_SIZE 4096
#define UI_THREAD_PRIORITY   5
#define MIN_60FPS_PERIOD_US  16667U
#define MIN_30FPS_PERIOD_US  33333U
#define MIN_24FPS_PERIOD_US  41667U
#define CHG_ANIM_PERIOD_MS       333U
#define CHG_ANIM_STEPS           6U
#define NIGHT_WAKE_TIMEOUT_MS    60000U /* 1 min inactivity before returning to night moon */

ZBUS_MSG_SUBSCRIBER_DEFINE(ui_evt_sub);

struct app_smf_obj {
	struct smf_ctx ctx;
	enum watch_power_state state_id;
	bool vbus_present;
	bool charging;
	int64_t last_activity_ms;
};

static struct app_smf_obj smf_obj;
static const struct smf_state pwr_states[];

static size_t active_idx;
static size_t total_apps;
static const struct watch_app_api *active_app;
static volatile int requested_screen_idx = -1;

static bool needs_redraw = true;
static bool force_full_flush = true;
static bool last_bl_popup_on;
static bool last_notif_on;
static bool last_quiet_on;
static bool last_weather_anim_on;
static bool last_settings_anim_on;
static bool last_sports_anim_on;
static bool last_hr_connected;
static bool last_hr_heart_on;
static uint8_t last_chg_step;
static int64_t last_vcom_flip_ms;
static uint32_t last_render_cyc;

static bool is_power_charging(const struct watch_power_msg *pwr)
{
	return (pwr != NULL) && pwr->vbus_present &&
	       (pwr->chg_state == WATCH_CHG_TRICKLE ||
		pwr->chg_state == WATCH_CHG_CC ||
		pwr->chg_state == WATCH_CHG_CV);
}

K_THREAD_STACK_DEFINE(ui_thread_stack, UI_THREAD_STACK_SIZE);
static struct k_thread ui_thread_data;

static const struct watch_app_api *get_app_at(size_t idx)
{
	size_t i = 0U;

	STRUCT_SECTION_FOREACH(watch_app_api, app) {
		if (i == idx) {
			return app;
		}
		i++;
	}
	return NULL;
}

static void switch_to_app(size_t new_idx)
{
	if (total_apps == 0U) {
		return;
	}
	new_idx %= total_apps;
	const struct watch_app_api *next = get_app_at(new_idx);

	if (next == NULL) {
		return;
	}
	if (active_app == next) {
		needs_redraw = true;
		return;
	}

	if (active_app != NULL) {
		if (active_app->on_exit != NULL) {
			active_app->on_exit();
		}
		if (active_app->sensor_leases != 0U) {
			sensor_mgr_release(active_app->sensor_leases);
		}
	}

	active_idx = new_idx;
	active_app = next;

	if (active_app->sensor_leases != 0U) {
		sensor_mgr_acquire(active_app->sensor_leases);
	}
	if (active_app->on_enter != NULL) {
		active_app->on_enter();
	}

	force_full_flush = true;
	needs_redraw = true;
}

/* =========================================================================
 * SMF State Callbacks (`WATCHFACE_IDLE`, `ACTIVE`, `USB_DOCKED`, `NIGHT_SLEEP`)
 * ========================================================================= */
static bool is_sports_keep_awake(void)
{
	return (active_app != NULL &&
		strcmp(active_app->name, "Sports") == 0 &&
		sports_mgr_is_active());
}

static bool should_enter_night_sleep(const struct app_smf_obj *s)
{
	return !s->vbus_present &&
	       feedback_mgr_is_quiet_hours_active() &&
	       !sports_mgr_is_active() &&
	       !notif_popup_is_active() &&
	       !feedback_mgr_is_finding_watch();
}

static uint32_t active_inactivity_timeout_ms(const struct app_smf_obj *s)
{
	if (should_enter_night_sleep(s)) {
		return NIGHT_WAKE_TIMEOUT_MS;
	}
	return (active_app != NULL && active_app->inactivity_timeout_ms > 0U)
		? active_app->inactivity_timeout_ms
		: 20000U;
}

static void idle_entry(void *o)
{
	struct app_smf_obj *s = (struct app_smf_obj *)o;

	s->state_id = WATCH_POWER_WATCHFACE_IDLE;
	/* Always park on Main Clock Face (index 0) in battery idle */
	if (active_idx != 0U) {
		switch_to_app(0U);
	} else {
		needs_redraw = true;
	}
	sensor_mgr_set_night_suspend(false);
	power_mgr_set_power_state(WATCH_POWER_WATCHFACE_IDLE);
	ble_mgr_set_power_state(WATCH_POWER_WATCHFACE_IDLE);
}

static enum smf_state_result idle_run(void *o)
{
	struct app_smf_obj *s = (struct app_smf_obj *)o;

	if (s->vbus_present) {
		smf_set_state(SMF_CTX(s), &pwr_states[WATCH_POWER_USB_DOCKED]);
	} else if (should_enter_night_sleep(s)) {
		smf_set_state(SMF_CTX(s), &pwr_states[WATCH_POWER_NIGHT_SLEEP]);
	}
	return SMF_EVENT_HANDLED;
}

static void active_entry(void *o)
{
	struct app_smf_obj *s = (struct app_smf_obj *)o;

	s->state_id = WATCH_POWER_ACTIVE;
	s->last_activity_ms = k_uptime_get();
	sensor_mgr_set_night_suspend(false);
	power_mgr_set_power_state(WATCH_POWER_ACTIVE);
	ble_mgr_set_power_state(WATCH_POWER_ACTIVE);
}

static enum smf_state_result active_run(void *o)
{
	struct app_smf_obj *s = (struct app_smf_obj *)o;

	if (s->vbus_present) {
		smf_set_state(SMF_CTX(s), &pwr_states[WATCH_POWER_USB_DOCKED]);
		return SMF_EVENT_HANDLED;
	}

	if (notif_popup_is_active() || is_sports_keep_awake()) {
		s->last_activity_ms = k_uptime_get();
		return SMF_EVENT_HANDLED;
	}

	uint32_t timeout_ms = active_inactivity_timeout_ms(s);

	if ((k_uptime_get() - s->last_activity_ms) >= (int64_t)timeout_ms) {
		if (should_enter_night_sleep(s)) {
			smf_set_state(SMF_CTX(s), &pwr_states[WATCH_POWER_NIGHT_SLEEP]);
		} else {
			smf_set_state(SMF_CTX(s), &pwr_states[WATCH_POWER_WATCHFACE_IDLE]);
		}
	}
	return SMF_EVENT_HANDLED;
}

static void usb_docked_entry(void *o)
{
	struct app_smf_obj *s = (struct app_smf_obj *)o;

	s->state_id = WATCH_POWER_USB_DOCKED;
	s->last_activity_ms = k_uptime_get();
	sensor_mgr_set_night_suspend(false);
	power_mgr_set_power_state(WATCH_POWER_USB_DOCKED);
	ble_mgr_set_power_state(WATCH_POWER_USB_DOCKED);
	needs_redraw = true;
}

static enum smf_state_result usb_docked_run(void *o)
{
	struct app_smf_obj *s = (struct app_smf_obj *)o;

	if (!s->vbus_present) {
		smf_set_state(SMF_CTX(s), &pwr_states[WATCH_POWER_ACTIVE]);
	}
	return SMF_EVENT_HANDLED;
}

static void night_sleep_entry(void *o)
{
	struct app_smf_obj *s = (struct app_smf_obj *)o;

	s->state_id = WATCH_POWER_NIGHT_SLEEP;
	/* Park on Main Clock Face (index 0) so any high-rate app sensor leases are released */
	if (active_idx != 0U) {
		switch_to_app(0U);
	}
	power_mgr_set_power_state(WATCH_POWER_NIGHT_SLEEP);
	ble_mgr_set_power_state(WATCH_POWER_NIGHT_SLEEP);
	sensor_mgr_set_night_suspend(true);
	force_full_flush = true;
	needs_redraw = true;
}

static enum smf_state_result night_sleep_run(void *o)
{
	struct app_smf_obj *s = (struct app_smf_obj *)o;

	if (s->vbus_present) {
		smf_set_state(SMF_CTX(s), &pwr_states[WATCH_POWER_USB_DOCKED]);
	} else if (!feedback_mgr_is_quiet_hours_active() || sports_mgr_is_active()) {
		smf_set_state(SMF_CTX(s), &pwr_states[WATCH_POWER_WATCHFACE_IDLE]);
	} else if (notif_popup_is_active() || feedback_mgr_is_finding_watch()) {
		smf_set_state(SMF_CTX(s), &pwr_states[WATCH_POWER_ACTIVE]);
	}
	return SMF_EVENT_HANDLED;
}

static void night_sleep_exit(void *o)
{
	ARG_UNUSED(o);
	sensor_mgr_set_night_suspend(false);
	force_full_flush = true;
	needs_redraw = true;
}

static const struct smf_state pwr_states[] = {
	[WATCH_POWER_WATCHFACE_IDLE] = SMF_CREATE_STATE(idle_entry, idle_run, NULL, NULL, NULL),
	[WATCH_POWER_ACTIVE]         = SMF_CREATE_STATE(active_entry, active_run, NULL, NULL, NULL),
	[WATCH_POWER_USB_DOCKED]     = SMF_CREATE_STATE(usb_docked_entry, usb_docked_run,
							NULL, NULL, NULL),
	[WATCH_POWER_NIGHT_SLEEP]    = SMF_CREATE_STATE(night_sleep_entry, night_sleep_run,
							night_sleep_exit, NULL, NULL),
};

/* =========================================================================
 * Event Dispatch & Rendering Loop
 * ========================================================================= */
static void handle_zbus_message(const struct zbus_channel *chan,
				const union watch_zbus_msg_buf *msg)
{
	if (chan == &chan_input) {
		smf_obj.last_activity_ms = k_uptime_get();
		if (smf_obj.state_id == WATCH_POWER_NIGHT_SLEEP && !smf_obj.vbus_present) {
			/* Any physical button wakes Night Sleep -> Main Clock Face (consume press) */
			if (active_idx != 0U) {
				switch_to_app(0U);
			}
			smf_set_state(SMF_CTX(&smf_obj), &pwr_states[WATCH_POWER_ACTIVE]);
			if (msg->input.button == WATCH_BTN_SW2_TOP_LEFT &&
			    msg->input.type == WATCH_INPUT_LONG_PRESS) {
				feedback_mgr_trigger_backlight_5s();
			}
			needs_redraw = true;
			return;
		}
		if (smf_obj.state_id == WATCH_POWER_WATCHFACE_IDLE && !smf_obj.vbus_present) {
			smf_set_state(SMF_CTX(&smf_obj), &pwr_states[WATCH_POWER_ACTIVE]);
		}

		/* Give ephemeral notification popup first refusal on physical buttons */
		if (notif_popup_on_input(&msg->input)) {
			needs_redraw = true;
			return;
		}

		/* Pressing any physical button silences an active "Find My Watch" alarm */
		if (msg->input.type == WATCH_INPUT_SHORT_PRESS &&
		    feedback_mgr_is_finding_watch()) {
			feedback_mgr_stop_find_my_watch();
			return;
		}

		/* Give active screen/popup first refusal on input (e.g. modal pickers) */
		if (active_app != NULL && active_app->on_input != NULL) {
			if (active_app->on_input(&msg->input)) {
				needs_redraw = true;
				return;
			}
		}

		/* Global Rule 1: Top-Left (SW_2) long-hold -> 5s cutout LED backlight */
		if (msg->input.button == WATCH_BTN_SW2_TOP_LEFT &&
		    msg->input.type == WATCH_INPUT_LONG_PRESS) {
			feedback_mgr_click();
			feedback_mgr_trigger_backlight_5s();
			needs_redraw = true;
			return;
		}

		/* Global Rule 2: Bottom-Right (SW_4) short press -> Cycle Screens */
		if (msg->input.button == WATCH_BTN_SW4_BOTTOM_RIGHT &&
		    msg->input.type == WATCH_INPUT_SHORT_PRESS) {
			switch_to_app((active_idx + 1U) % total_apps);
			feedback_mgr_click();
			return;
		}
		return;
	}

	struct watch_app_event evt;

	if (chan == &chan_power) {
		smf_obj.vbus_present = msg->power.vbus_present;
		smf_obj.charging = is_power_charging(&msg->power);
		evt.kind = WATCH_EVT_POWER;
		evt.data = msg;
	} else if (chan == &chan_ble) {
		evt.kind = WATCH_EVT_BLE;
		evt.data = msg;
	} else if (chan == &chan_time) {
		evt.kind = WATCH_EVT_TIME;
		evt.data = msg;
	} else if (chan == &chan_sensor) {
		evt.kind = WATCH_EVT_SENSOR;
		evt.data = msg;
	} else if (chan == &chan_hr) {
		evt.kind = WATCH_EVT_HR;
		evt.data = msg;
	} else {
		return;
	}

	if (feedback_mgr_is_backlight_popup_on() != last_bl_popup_on ||
	    feedback_mgr_is_quiet_hours_active() != last_quiet_on ||
	    notif_popup_is_active() != last_notif_on ||
	    notif_popup_take_dirty()) {
		needs_redraw = true;
	}

	if (smf_obj.state_id == WATCH_POWER_NIGHT_SLEEP) {
		if (chan == &chan_time) {
			needs_redraw = true;
		}
	} else if (active_app != NULL && active_app->on_event != NULL) {
		if (active_app->on_event(&evt)) {
			needs_redraw = true;
		}
	}
}

static uint32_t current_anim_period_us(void)
{
	if (smf_obj.state_id == WATCH_POWER_NIGHT_SLEEP) {
		return 0U;
	}

	uint32_t period_us = 0U;

	if (notif_popup_needs_anim()) {
		period_us = MIN_24FPS_PERIOD_US;
	} else if (!notif_popup_is_active() &&
		   active_app != NULL && active_app->active_tick_ms > 0U &&
		   smf_obj.state_id != WATCH_POWER_WATCHFACE_IDLE) {
		uint32_t tick_ms = active_app->active_tick_ms;

		period_us = (tick_ms <= 20U) ? MIN_60FPS_PERIOD_US :
			    (tick_ms == 33U) ? MIN_30FPS_PERIOD_US :
					       (tick_ms * 1000U);
	}

	if (!notif_popup_is_active() &&
	    active_app != NULL && strcmp(active_app->name, "Media") == 0 &&
	    media_app_needs_anim()) {
		if (period_us == 0U || MIN_24FPS_PERIOD_US < period_us) {
			period_us = MIN_24FPS_PERIOD_US;
		}
	}

	if (!notif_popup_is_active() &&
	    (weather_app_needs_anim() || settings_app_needs_anim() ||
	     (active_app != NULL && strcmp(active_app->name, "Sports") == 0 &&
	      sports_app_needs_anim()))) {
		uint32_t spin_us = 125000U; /* 8 FPS weather/radar, HR scanner & Sports spinner */

		if (period_us == 0U || spin_us < period_us) {
			period_us = spin_us;
		}
	}

	if (!notif_popup_is_active() &&
	    active_app != NULL && strcmp(active_app->name, "Sports") == 0 &&
	    sports_app_needs_1hz_tick()) {
		uint32_t sp_us = 1000000U; /* 1 Hz active workout duration timer */

		if (period_us == 0U || sp_us < period_us) {
			period_us = sp_us;
		}
	}

	return period_us;
}

static void process_pending_screen_request(void)
{
	int req = requested_screen_idx;

	if (req >= 0) {
		requested_screen_idx = -1;
		smf_obj.last_activity_ms = k_uptime_get();
		if ((smf_obj.state_id == WATCH_POWER_WATCHFACE_IDLE ||
		     smf_obj.state_id == WATCH_POWER_NIGHT_SLEEP) &&
		    !smf_obj.vbus_present) {
			smf_set_state(SMF_CTX(&smf_obj), &pwr_states[WATCH_POWER_ACTIVE]);
		}
		switch_to_app((size_t)req);
	}
}

static void render_and_flush_now(void)
{
	if (active_app == NULL || active_app->on_render == NULL) {
		return;
	}

	last_render_cyc = k_cycle_get_32();

	bool notif_on = notif_popup_is_active();

	last_notif_on = notif_on;
	(void)notif_popup_take_dirty();
	if (notif_on) {
		notif_popup_render();
	} else if (smf_obj.state_id == WATCH_POWER_NIGHT_SLEEP) {
		night_moon_view_render();
	} else {
		active_app->on_render(smf_obj.state_id);
	}
	last_bl_popup_on = feedback_mgr_is_backlight_popup_on();
	last_quiet_on = feedback_mgr_is_quiet_hours_active();
	last_weather_anim_on = weather_app_needs_anim();
	last_settings_anim_on = settings_app_needs_anim();
	last_sports_anim_on = sports_app_needs_anim();
	{
		struct watch_hr_msg hr_snap;

		hr_mgr_get_snapshot(&hr_snap);
		last_hr_connected = (hr_snap.state == WATCH_HR_STATE_CONNECTED);
		last_hr_heart_on = hr_mgr_get_heart_flash_phase(NULL);
	}
	ui_draw_backlight_time_popup();

	int64_t now_ms = k_uptime_get();

	last_chg_step = (uint8_t)((now_ms / (int64_t)CHG_ANIM_PERIOD_MS) % CHG_ANIM_STEPS);
	bool flip_vcom = false;

	if ((now_ms - last_vcom_flip_ms) >= 250) {
		flip_vcom = true;
		last_vcom_flip_ms = now_ms;
	}

	if (force_full_flush) {
		force_full_flush = false;
		(void)lpm013m126a_flush_fb();
	} else {
		(void)lpm013m126a_flush_dirty(flip_vcom, NULL);
	}
	needs_redraw = false;
}

static k_timeout_t compute_event_sleep_timeout(void)
{
	if (requested_screen_idx >= 0 || needs_redraw) {
		return K_NO_WAIT;
	}

	uint32_t anim_us = current_anim_period_us();
	uint32_t hr_toggle_ms = 0U;
	uint32_t chg_rem_ms = 0U;

	if (smf_obj.state_id != WATCH_POWER_NIGHT_SLEEP) {
		(void)hr_mgr_get_heart_flash_phase(&hr_toggle_ms);
	}
	if (smf_obj.charging) {
		chg_rem_ms = CHG_ANIM_PERIOD_MS -
			     (uint32_t)(k_uptime_get() % (int64_t)CHG_ANIM_PERIOD_MS) + 2U;
	}

	if (anim_us > 0U) {
		uint32_t elapsed_us = k_cyc_to_us_floor32(k_cycle_get_32() - last_render_cyc);
		uint32_t rem_us = (elapsed_us >= anim_us) ? 0U : (anim_us - elapsed_us);

		if (hr_toggle_ms > 0U) {
			uint32_t hr_us = (hr_toggle_ms + 3U) * 1000U;

			if (hr_us < rem_us) {
				rem_us = hr_us;
			}
		}
		if (chg_rem_ms > 0U) {
			uint32_t chg_us = chg_rem_ms * 1000U;

			if (chg_us < rem_us) {
				rem_us = chg_us;
			}
		}
		return (rem_us == 0U) ? K_NO_WAIT : K_USEC(rem_us);
	}

	bool has_limit = false;
	uint32_t min_wait_ms = UINT32_MAX;

	if (hr_toggle_ms > 0U) {
		min_wait_ms = hr_toggle_ms + 3U;
		has_limit = true;
	}
	if (chg_rem_ms > 0U && chg_rem_ms < min_wait_ms) {
		min_wait_ms = chg_rem_ms;
		has_limit = true;
	}
	uint32_t notif_rem = notif_popup_remaining_ms();

	if (notif_rem > 0U && (notif_rem + 5U) < min_wait_ms) {
		min_wait_ms = notif_rem + 5U;
		has_limit = true;
	}
	if (smf_obj.state_id == WATCH_POWER_ACTIVE &&
	    !notif_popup_is_active() &&
	    !is_sports_keep_awake()) {
		uint32_t timeout_ms = active_inactivity_timeout_ms(&smf_obj);
		int64_t elapsed = k_uptime_get() - smf_obj.last_activity_ms;

		if (elapsed >= (int64_t)timeout_ms) {
			return K_NO_WAIT;
		}
		uint32_t act_rem = (uint32_t)((int64_t)timeout_ms - elapsed) + 5U;

		if (act_rem < min_wait_ms) {
			min_wait_ms = act_rem;
			has_limit = true;
		}
	}
	if (has_limit) {
		return K_MSEC(min_wait_ms);
	}
	/* In WATCHFACE_IDLE and static non-charging USB_DOCKED screens, sleep 0% CPU until zbus event */
	return K_FOREVER;
}

static void ui_app_thread_entry(void *p1, void *p2, void *p3)
{
	ARG_UNUSED(p1);
	ARG_UNUSED(p2);
	ARG_UNUSED(p3);

	(void)zbus_obs_attach_to_thread(&ui_evt_sub);

	struct watch_power_msg boot_pwr;

	power_mgr_get_snapshot(&boot_pwr);
	smf_obj.vbus_present = boot_pwr.vbus_present;
	smf_obj.charging = is_power_charging(&boot_pwr);
	smf_obj.last_activity_ms = k_uptime_get();

	switch_to_app(0U);

	if (smf_obj.vbus_present) {
		smf_set_initial(SMF_CTX(&smf_obj), &pwr_states[WATCH_POWER_USB_DOCKED]);
	} else if (should_enter_night_sleep(&smf_obj)) {
		smf_set_initial(SMF_CTX(&smf_obj), &pwr_states[WATCH_POWER_NIGHT_SLEEP]);
	} else {
		smf_set_initial(SMF_CTX(&smf_obj), &pwr_states[WATCH_POWER_WATCHFACE_IDLE]);
	}

	render_and_flush_now();

	while (1) {
		process_pending_screen_request();

		const struct zbus_channel *chan = NULL;
		union watch_zbus_msg_buf msg_buf;
		k_timeout_t wait_to = compute_event_sleep_timeout();
		bool got_msg = (zbus_sub_wait_msg(&ui_evt_sub, &chan, &msg_buf, wait_to) == 0);

		if (got_msg) {
			handle_zbus_message(chan, &msg_buf);
			/* Drain any burst of queued messages before rendering once */
			while (zbus_sub_wait_msg(&ui_evt_sub, &chan, &msg_buf, K_NO_WAIT) == 0) {
				handle_zbus_message(chan, &msg_buf);
			}
		}

		process_pending_screen_request();
		(void)smf_run_state(SMF_CTX(&smf_obj));

		struct watch_hr_msg hr_now;

		hr_mgr_get_snapshot(&hr_now);
		bool hr_conn_now = (hr_now.state == WATCH_HR_STATE_CONNECTED);
		bool hr_heart_now = hr_mgr_get_heart_flash_phase(NULL);
		uint8_t chg_step_now = (uint8_t)((k_uptime_get() / (int64_t)CHG_ANIM_PERIOD_MS) % CHG_ANIM_STEPS);

		if (notif_popup_is_active() != last_notif_on ||
		    notif_popup_take_dirty() ||
		    feedback_mgr_is_backlight_popup_on() != last_bl_popup_on ||
		    feedback_mgr_is_quiet_hours_active() != last_quiet_on ||
		    (smf_obj.state_id != WATCH_POWER_NIGHT_SLEEP &&
		     (weather_app_needs_anim() != last_weather_anim_on ||
		      settings_app_needs_anim() != last_settings_anim_on ||
		      sports_app_needs_anim() != last_sports_anim_on ||
		      hr_conn_now != last_hr_connected ||
		      hr_heart_now != last_hr_heart_on ||
		      (smf_obj.charging && chg_step_now != last_chg_step)))) {
			needs_redraw = true;
		}

		uint32_t anim_us = current_anim_period_us();
		bool anim_due = (anim_us > 0U) &&
				(!got_msg ||
				 k_cyc_to_us_floor32(k_cycle_get_32() - last_render_cyc) >= anim_us);

		if (needs_redraw || anim_due) {
			render_and_flush_now();
		}
	}
}

int app_mgr_start(void)
{
	total_apps = 0U;
	STRUCT_SECTION_FOREACH(watch_app_api, app) {
		ARG_UNUSED(app);
		total_apps++;
	}
	if (total_apps == 0U) {
		return -ENOENT;
	}

	last_vcom_flip_ms = k_uptime_get();

	k_thread_create(&ui_thread_data, ui_thread_stack,
			K_THREAD_STACK_SIZEOF(ui_thread_stack),
			ui_app_thread_entry, NULL, NULL, NULL,
			UI_THREAD_PRIORITY, 0, K_NO_WAIT);
	k_thread_name_set(&ui_thread_data, "ui_app");
	return 0;
}

size_t app_mgr_get_app_count(void)
{
	return total_apps;
}

size_t app_mgr_get_active_index(void)
{
	return active_idx;
}

const char *app_mgr_get_active_name(void)
{
	return (active_app != NULL) ? active_app->name : "None";
}

enum watch_power_state app_mgr_get_power_state(void)
{
	return smf_obj.state_id;
}

const char *app_mgr_power_state_str(enum watch_power_state st)
{
	switch (st) {
	case WATCH_POWER_USB_DOCKED:
		return "USB_DOCKED";
	case WATCH_POWER_ACTIVE:
		return "ACTIVE";
	case WATCH_POWER_NIGHT_SLEEP:
		return "NIGHT_SLEEP";
	case WATCH_POWER_WATCHFACE_IDLE:
	default:
		return "WATCHFACE_IDLE";
	}
}

void app_mgr_request_screen(size_t index)
{
	if (total_apps == 0U) {
		return;
	}
	requested_screen_idx = (int)(index % total_apps);
	/* Publish a harmless current-state notify on chan_ble to wake zbus_sub_wait_msg */
	(void)zbus_chan_notify(&chan_ble, K_MSEC(10));
}

void app_mgr_cycle_next_screen(void)
{
	if (total_apps == 0U) {
		return;
	}
	int cur = (requested_screen_idx >= 0) ? requested_screen_idx : (int)active_idx;

	app_mgr_request_screen(((size_t)cur + 1U) % total_apps);
}
