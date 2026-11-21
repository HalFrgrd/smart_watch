/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Screen 3: Sensor Reading & Debugging Screen (Non-Interactive Data Dump)
 *
 * Controls:
 *   - SW_2 (Top-Left)     : Previous sensor debug mode (wraps) / Hold = 5s Backlight
 *   - SW_3 (Bottom-Left)  : Next sensor debug mode (wraps)
 *   - SW_1 (Top-Right)    : Cycle X-axis timescale in Temp/RH Graph mode (15M/1H/6H/24H),
 *                           or force immediate BMI270 status refresh in BMI Log mode
 *   - SW_4 (Bottom-Right) : Handled globally by app_mgr -> immediately cycles to next screen
 *
 * Selected mode and chart X-axis span are persisted in static RAM across screen switches.
 */

#include "app_mgr/watch_app.h"
#include "hal/lpm013m126a.h"
#include "managers/feedback_mgr.h"
#include "managers/power_mgr.h"
#include "managers/sensor_mgr.h"
#include "ui/fonts.h"
#include "ui/gfx.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

enum sensor_debug_mode {
	SDBG_MODE_BMI_LOG = 0,
	SDBG_MODE_ENV_GRAPHS,
	SDBG_MODE_POWER,
	SDBG_MODE_COUNT
};

struct env_span_cfg {
	uint16_t span_min;
	const char *badge;
	const char *left_lbl;
	const char *mid_lbl;
};

static const struct env_span_cfg env_spans[] = {
	{   15U, "15M", "-15M", "-8M"  },
	{   60U, "1H",  "-1H",  "-30M" },
	{  360U, "6H",  "-6H",  "-3H"  },
	{ 1440U, "24H", "-24H", "-12H" },
};

/* Persisted in RAM across screen switches so returning restores exact view */
static uint8_t cur_mode = (uint8_t)SDBG_MODE_BMI_LOG;
static uint8_t env_span_idx = 1U; /* Default: 1H */

static const char *activity_str(enum imu_activity act)
{
	switch (act) {
	case IMU_ACT_STILL:   return "STILL";
	case IMU_ACT_WALK:    return "WALK";
	case IMU_ACT_RUN:     return "RUN";
	case IMU_ACT_UNKNOWN:
	default:              return "UNK";
	}
}

static const char *gesture_str(enum imu_wrist_gesture g)
{
	switch (g) {
	case IMU_GEST_PUSH_DOWN: return "PUSH DN";
	case IMU_GEST_PIVOT_UP:  return "PIVOT UP";
	case IMU_GEST_SHAKE:     return "SHAKE";
	case IMU_GEST_FLICK_IN:  return "FLICK IN";
	case IMU_GEST_FLICK_OUT: return "FLICK OUT";
	case IMU_GEST_UNKNOWN:
	default:                 return "GESTURE";
	}
}

static void draw_left_scrollbar(void)
{
	const uint16_t track_x = 2U;
	const uint16_t track_w = 4U;
	const uint16_t track_y = 22U;
	const uint16_t track_h = 148U;

	gfx_draw_rect(track_x, track_y, track_w, track_h, 1U, LPM_BLACK);

	uint16_t thumb_h = (uint16_t)(track_h / (uint16_t)SDBG_MODE_COUNT);
	uint16_t thumb_y = (uint16_t)(track_y + (uint16_t)cur_mode * thumb_h);

	if (cur_mode == (uint8_t)(SDBG_MODE_COUNT - 1U)) {
		thumb_h = (uint16_t)((track_y + track_h) - thumb_y);
	}
	gfx_fill_rect(track_x, thumb_y, track_w, thumb_h, LPM_BLACK);
}

static void draw_header(const char *title, const char *badge, uint8_t badge_bg, uint8_t badge_fg)
{
	gfx_fill_rect(0U, 0U, LPM_WIDTH, 18U, LPM_BLACK);
	ui_draw_text(6U, 5U, title, LPM_WHITE, LPM_BLACK, 1U);

	if (badge != NULL && badge[0] != '\0') {
		uint16_t bw = (uint16_t)(ui_text_width(badge, 1U) + 8U);
		uint16_t bx = (uint16_t)(LPM_WIDTH - bw - 4U);

		gfx_fill_rect(bx, 3U, bw, 12U, badge_bg);
		ui_draw_text((uint16_t)(bx + 4U), 5U, badge, badge_fg, badge_bg, 1U);
	}
}

static void render_bmi_log(void)
{
	struct sensor_bmi_debug_state dbg;

	sensor_mgr_get_bmi_debug(&dbg);

	draw_header("BMI270 LOG",
		    dbg.wearable_ready ? "WEAR" : "ERR",
		    dbg.wearable_ready ? LPM_GREEN : LPM_RED,
		    dbg.wearable_ready ? LPM_BLACK : LPM_WHITE);
	draw_left_scrollbar();

	/* Top Summary Card: Steps + Current Activity */
	gfx_draw_rect(9U, 22U, 164U, 30U, 1U, LPM_BLACK);
	ui_draw_text(13U, 25U, "STEPS", LPM_BLACK, LPM_WHITE, 1U);

	char step_buf[16];
	unsigned int steps_clamped = (dbg.steps > 999999U) ? 999999U : (unsigned int)dbg.steps;

	snprintf(step_buf, sizeof(step_buf), "%u", steps_clamped);
	ui_draw_text(13U, 35U, step_buf, LPM_BLACK, LPM_WHITE, 2U);

	/* Activity pill on right side of summary card */
	const char *act_txt = activity_str(dbg.activity);
	uint8_t act_bg = LPM_WHITE;
	uint8_t act_fg = LPM_BLACK;

	if (dbg.activity == IMU_ACT_WALK) {
		act_bg = LPM_GREEN;
		act_fg = LPM_BLACK;
	} else if (dbg.activity == IMU_ACT_RUN) {
		act_bg = LPM_RED;
		act_fg = LPM_WHITE;
	}

	const uint16_t pill_w = 42U;
	const uint16_t pill_x = (uint16_t)(169U - pill_w);

	gfx_fill_rect(pill_x, 25U, pill_w, 13U, act_bg);
	gfx_draw_rect(pill_x, 25U, pill_w, 13U, 1U, LPM_BLACK);
	uint16_t tw = ui_text_width(act_txt, 1U);

	ui_draw_text((uint16_t)(pill_x + (pill_w - tw) / 2U), 28U, act_txt, act_fg, act_bg, 1U);

	char evt_cnt[16];
	unsigned int ev_tot = (dbg.event_total > 9999U) ? 9999U : (unsigned int)dbg.event_total;

	snprintf(evt_cnt, sizeof(evt_cnt), "EVT:%u", ev_tot);
	uint16_t ew = ui_text_width(evt_cnt, 1U);

	ui_draw_text((uint16_t)(169U - ew), 41U, evt_cnt, LPM_BLUE, LPM_WHITE, 1U);

	/* Event Log Header */
	ui_draw_text(10U, 56U, "EVENT LOG", LPM_BLACK, LPM_WHITE, 1U);
	ui_draw_text(134U, 56U, "NEWEST", LPM_BLACK, LPM_WHITE, 1U);
	gfx_draw_hline(9U, 65U, 164U, LPM_BLACK);

	if (dbg.log_count == 0U) {
		ui_draw_text(14U, 76U, "NO EVENTS YET", LPM_BLACK, LPM_WHITE, 1U);
		return;
	}

	/* Render up to 8 newest timestamped hardware events */
	const int max_rows = 8;
	int rows = ((int)dbg.log_count < max_rows) ? (int)dbg.log_count : max_rows;

	for (int i = 0; i < rows; i++) {
		const struct sensor_bmi_log_entry *e = &dbg.log[i];
		uint16_t ry = (uint16_t)(69 + i * 13);
		char ts[12];
		char desc[20];
		uint8_t desc_col = LPM_BLACK;

		snprintf(ts, sizeof(ts), "%02u:%02u:%02u",
			 (unsigned int)(e->hour % 24U),
			 (unsigned int)(e->min % 60U),
			 (unsigned int)(e->sec % 60U));

		switch ((enum sensor_bmi_evt_kind)e->kind) {
		case SENSOR_BMI_EVT_WRIST_WAKE:
			snprintf(desc, sizeof(desc), "WRIST WAKE");
			desc_col = LPM_BLUE;
			break;
		case SENSOR_BMI_EVT_GESTURE:
			snprintf(desc, sizeof(desc), "%s",
				 gesture_str((enum imu_wrist_gesture)e->detail));
			desc_col = LPM_MAGENTA;
			break;
		case SENSOR_BMI_EVT_ACTIVITY:
			snprintf(desc, sizeof(desc), "ACT:%s",
				 activity_str((enum imu_activity)e->detail));
			desc_col = (e->detail == (uint8_t)IMU_ACT_RUN) ? LPM_RED : LPM_BLACK;
			break;
		case SENSOR_BMI_EVT_STEPS: {
			unsigned int sc = (e->steps > 999999U) ? 999999U : (unsigned int)e->steps;

			snprintf(desc, sizeof(desc), "STEP %u", sc);
			desc_col = LPM_BLACK;
			break;
		}
		case SENSOR_BMI_EVT_BOOT:
		default:
			snprintf(desc, sizeof(desc), (e->detail != 0U) ? "WEARABLE OK" : "WEAR ERR");
			desc_col = (e->detail != 0U) ? LPM_BLACK : LPM_RED;
			break;
		}

		if (i == 0) {
			gfx_fill_rect(9U, (uint16_t)(ry - 1U), 2U, 9U, LPM_BLACK);
		}
		ui_draw_text(13U, ry, ts, LPM_BLACK, LPM_WHITE, 1U);
		ui_draw_text(67U, ry, desc, desc_col, LPM_WHITE, 1U);
	}
}

static void draw_series_chart(uint16_t x, uint16_t y, uint16_t w, uint16_t h,
			      const float *vals, uint16_t count,
			      float v_min, float v_max, float min_span,
			      uint8_t line_col,
			      const struct env_span_cfg *span)
{
	/* Plot frame + subtle dotted midline */
	gfx_draw_rect(x, y, w, h, 1U, LPM_BLACK);
	uint16_t mid_y = (uint16_t)(y + h / 2U);

	for (uint16_t dx = (uint16_t)(x + 3U); dx < (uint16_t)(x + w - 2U); dx += 4U) {
		lpm_fb_set_pixel(dx, mid_y, LPM_BLACK);
	}

	if (count == 0U) {
		ui_draw_text((uint16_t)(x + 56U), (uint16_t)(y + (h / 2U) - 3U),
			     "NO DATA", LPM_BLACK, LPM_WHITE, 1U);
	} else {
		float lo = v_min;
		float hi = v_max;

		if ((hi - lo) < min_span) {
			float mid = 0.5f * (lo + hi);

			lo = mid - 0.5f * min_span;
			hi = mid + 0.5f * min_span;
		} else {
			float pad = (hi - lo) * 0.10f;

			lo -= pad;
			hi += pad;
		}

		int plot_x0 = (int)x + 3;
		int plot_w  = (int)w - 6;
		int plot_y0 = (int)y + 3;
		int plot_h  = (int)h - 6;

		int prev_px = plot_x0;
		int prev_py = plot_y0 + plot_h / 2;

		for (uint16_t i = 0U; i < count; i++) {
			float norm = (vals[i] - lo) / (hi - lo);

			if (norm < 0.0f) {
				norm = 0.0f;
			}
			if (norm > 1.0f) {
				norm = 1.0f;
			}

			int px = (count <= 1U)
					 ? (plot_x0 + plot_w)
					 : (plot_x0 + ((int)i * plot_w) / (int)(count - 1U));
			int py = plot_y0 + plot_h - (int)lroundf(norm * (float)plot_h);

			if (i > 0U) {
				lpm_fb_draw_line_thick((int16_t)prev_px, (int16_t)prev_py,
						       (int16_t)px, (int16_t)py, line_col);
			}
			prev_px = px;
			prev_py = py;
		}

		/* Highlight newest point */
		gfx_fill_rect((uint16_t)(prev_px - 1), (uint16_t)(prev_py - 1), 3U, 3U, LPM_BLACK);
	}

	/* X-axis timescale labels */
	uint16_t ly = (uint16_t)(y + h + 2U);

	ui_draw_text(x, ly, span->left_lbl, LPM_BLACK, LPM_WHITE, 1U);
	uint16_t mw = ui_text_width(span->mid_lbl, 1U);

	ui_draw_text((uint16_t)(x + (w - mw) / 2U), ly, span->mid_lbl, LPM_BLACK, LPM_WHITE, 1U);
	uint16_t nw = ui_text_width("NOW", 1U);

	ui_draw_text((uint16_t)(x + w - nw), ly, "NOW", LPM_BLACK, LPM_WHITE, 1U);
}

static void render_env_graphs(void)
{
	const struct env_span_cfg *span = &env_spans[env_span_idx % ARRAY_SIZE(env_spans)];
	struct sensor_env_history hist;
	struct watch_sensor_msg snap;

	sensor_mgr_get_snapshot(&snap);
	sensor_mgr_get_env_history(span->span_min, &hist);

	draw_header("TEMP / RH", span->badge, LPM_YELLOW, LPM_BLACK);
	draw_left_scrollbar();

	/* --- Top Chart: Temperature (C) --- */
	char live_t[16];
	char rng_t[32];
	int t10 = (int)lroundf(snap.temp_c * 10.0f);

	t10 = CLAMP(t10, -400, 1250);
	snprintf(live_t, sizeof(live_t), "%d.%dC", t10 / 10, (t10 < 0 ? -t10 : t10) % 10);

	ui_draw_text(10U, 22U, "TEMP", LPM_RED, LPM_WHITE, 1U);
	ui_draw_text(40U, 22U, live_t, LPM_BLACK, LPM_WHITE, 1U);

	if (hist.count > 0U) {
		int lo10 = CLAMP((int)lroundf(hist.temp_min * 10.0f), -400, 1250);
		int hi10 = CLAMP((int)lroundf(hist.temp_max * 10.0f), -400, 1250);

		snprintf(rng_t, sizeof(rng_t), "%d.%d-%d.%d",
			 lo10 / 10, (lo10 < 0 ? -lo10 : lo10) % 10,
			 hi10 / 10, (hi10 < 0 ? -hi10 : hi10) % 10);
		uint16_t rw = ui_text_width(rng_t, 1U);

		ui_draw_text((uint16_t)(172U - rw), 22U, rng_t, LPM_BLACK, LPM_WHITE, 1U);
	}

	draw_series_chart(10U, 32U, 162U, 50U,
			  hist.temp_c, hist.count,
			  hist.temp_min, hist.temp_max, 2.0f,
			  LPM_RED, span);

	/* --- Bottom Chart: Relative Humidity (%RH) --- */
	char live_h[16];
	char rng_h[20];
	int hi_now = CLAMP((int)lroundf(snap.rh_pct), 0, 100);

	snprintf(live_h, sizeof(live_h), "%d%%", hi_now);

	ui_draw_text(10U, 97U, "HUMID", LPM_BLUE, LPM_WHITE, 1U);
	ui_draw_text(46U, 97U, live_h, LPM_BLACK, LPM_WHITE, 1U);

	if (hist.count > 0U) {
		int hlo = CLAMP((int)lroundf(hist.rh_min), 0, 100);
		int hhi = CLAMP((int)lroundf(hist.rh_max), 0, 100);

		snprintf(rng_h, sizeof(rng_h), "%d-%d%%", hlo, hhi);
		uint16_t rw = ui_text_width(rng_h, 1U);

		ui_draw_text((uint16_t)(172U - rw), 97U, rng_h, LPM_BLACK, LPM_WHITE, 1U);
	}

	draw_series_chart(10U, 107U, 162U, 50U,
			  hist.rh_pct, hist.count,
			  hist.rh_min, hist.rh_max, 10.0f,
			  LPM_BLUE, span);
}

static const char *chg_short_str(enum watch_chg_state st)
{
	switch (st) {
	case WATCH_CHG_TRICKLE:  return "TRKL";
	case WATCH_CHG_CC:       return "CC";
	case WATCH_CHG_CV:       return "CV";
	case WATCH_CHG_COMPLETE: return "FULL";
	case WATCH_CHG_IDLE:
	default:                 return "IDLE";
	}
}

static const char *chg_long_str(enum watch_chg_state st)
{
	switch (st) {
	case WATCH_CHG_TRICKLE:  return "TRICKLE";
	case WATCH_CHG_CC:       return "CC FAST";
	case WATCH_CHG_CV:       return "CV TOP";
	case WATCH_CHG_COMPLETE: return "COMPLETE";
	case WATCH_CHG_IDLE:
	default:                 return "IDLE";
	}
}

static void draw_kv_row(uint16_t y, const char *key, const char *val, uint8_t val_col)
{
	ui_draw_text(12U, y, key, LPM_BLACK, LPM_WHITE, 1U);
	uint16_t vw = ui_text_width(val, 1U);

	ui_draw_text((uint16_t)(170U - vw), y, val, val_col, LPM_WHITE, 1U);
	gfx_draw_hline(10U, (uint16_t)(y + 11U), 162U, LPM_BLACK);
}

static void render_power_debug(void)
{
	struct watch_power_msg pwr;

	power_mgr_get_snapshot(&pwr);

	uint8_t badge_bg = pwr.vbus_present ? LPM_CYAN : LPM_GREEN;

	draw_header("POWER / BATT", chg_short_str(pwr.chg_state), badge_bg, LPM_BLACK);
	draw_left_scrollbar();

	int soc = CLAMP((int)lroundf(pwr.soc_pct), 0, 100);
	int soh = CLAMP((int)lroundf(pwr.soh_pct), 0, 100);

	/* Top Summary Card: Large SoC% + SoH% + Charge Bar */
	gfx_draw_rect(9U, 22U, 164U, 42U, 1U, LPM_BLACK);

	char soc_buf[12];
	char soh_buf[16];

	snprintf(soc_buf, sizeof(soc_buf), "%d%%", soc);
	snprintf(soh_buf, sizeof(soh_buf), "SOH %d%%", soh);

	ui_draw_text(13U, 26U, "SOC", LPM_BLACK, LPM_WHITE, 1U);
	ui_draw_text(13U, 36U, soc_buf, LPM_BLACK, LPM_WHITE, 2U);

	uint16_t sw = ui_text_width(soh_buf, 1U);

	ui_draw_text((uint16_t)(169U - sw), 26U, soh_buf, LPM_BLUE, LPM_WHITE, 1U);

	/* Horizontal SoC progress bar inside summary card */
	const uint16_t bar_x = 80U;
	const uint16_t bar_y = 39U;
	const uint16_t bar_w = 88U;
	const uint16_t bar_h = 12U;

	gfx_draw_rect(bar_x, bar_y, bar_w, bar_h, 1U, LPM_BLACK);
	uint16_t fill_w = (uint16_t)(((uint32_t)(bar_w - 4U) * (uint32_t)soc) / 100U);
	uint8_t fill_col = (soc <= 15) ? LPM_RED : (pwr.vbus_present ? LPM_CYAN : LPM_GREEN);

	if (fill_w > 0U) {
		gfx_fill_rect((uint16_t)(bar_x + 2U), (uint16_t)(bar_y + 2U),
			      fill_w, (uint16_t)(bar_h - 4U), fill_col);
	}

	/* Detailed Electrical & Fuel Gauge Rows */
	char vbat_buf[24];
	char ibat_buf[24];
	char est_buf[24];

	int v_mv = CLAMP((int)lroundf(pwr.vbat_v * 1000.0f), 0, 9999);
	int i_10 = CLAMP((int)lroundf(pwr.ibat_ma * 10.0f), -9999, 9999);
	int i_abs = (i_10 < 0) ? -i_10 : i_10;

	snprintf(vbat_buf, sizeof(vbat_buf), "%d.%02d V", v_mv / 1000, (v_mv % 1000) / 10);
	snprintf(ibat_buf, sizeof(ibat_buf), "%c%d.%d mA",
		 (i_10 < 0) ? '-' : '+', i_abs / 10, i_abs % 10);

	draw_kv_row(70U,  "VBAT", vbat_buf, LPM_BLACK);
	draw_kv_row(86U,  "IBAT", ibat_buf, (i_10 > 0) ? LPM_GREEN : LPM_BLACK);
	draw_kv_row(102U, "VBUS", pwr.vbus_present ? "USB 5V" : "BATTERY",
		    pwr.vbus_present ? LPM_BLUE : LPM_BLACK);
	draw_kv_row(118U, "CHARGER", chg_long_str(pwr.chg_state), LPM_BLACK);

	if (pwr.vbus_present && pwr.ttf_min >= 0) {
		int mins = CLAMP((int)pwr.ttf_min, 0, 99999);

		snprintf(est_buf, sizeof(est_buf), "%dh %02dm", mins / 60, mins % 60);
		draw_kv_row(134U, "TIME FULL", est_buf, LPM_BLUE);
	} else if (!pwr.vbus_present && pwr.tte_min >= 0) {
		int mins = CLAMP((int)pwr.tte_min, 0, 99999);

		snprintf(est_buf, sizeof(est_buf), "%dh %02dm", mins / 60, mins % 60);
		draw_kv_row(134U, "TIME LEFT", est_buf, LPM_BLACK);
	} else {
		draw_kv_row(134U, pwr.vbus_present ? "TIME FULL" : "TIME LEFT", "---", LPM_BLACK);
	}

	/* Bottom note */
	ui_draw_text(12U, 152U, "PMIC: NPM1300 FG", LPM_BLACK, LPM_WHITE, 1U);
}

static void sensors_on_enter(void)
{
	sensor_mgr_poll_bmi_now();
	power_mgr_request_immediate_publish();
}

static void sensors_on_render(enum watch_power_state pwr_state)
{
	ARG_UNUSED(pwr_state);

	gfx_clear(LPM_WHITE);

	if (cur_mode == (uint8_t)SDBG_MODE_BMI_LOG) {
		render_bmi_log();
	} else if (cur_mode == (uint8_t)SDBG_MODE_ENV_GRAPHS) {
		render_env_graphs();
	} else {
		render_power_debug();
	}

	(void)lpm013m126a_flush_dirty(false, NULL);
}

static bool sensors_on_input(const struct watch_input_msg *in)
{
	if (in == NULL) {
		return false;
	}

	/* Left buttons scroll debug modes (wrap-around); Bottom-Right falls through to app_mgr */
	if (in->type == WATCH_INPUT_SHORT_PRESS) {
		if (in->button == WATCH_BTN_SW2_TOP_LEFT) {
			cur_mode = (cur_mode == 0U)
					   ? (uint8_t)(SDBG_MODE_COUNT - 1U)
					   : (uint8_t)(cur_mode - 1U);
			feedback_mgr_click();
			return true;
		}
		if (in->button == WATCH_BTN_SW3_BOTTOM_LEFT) {
			cur_mode = (uint8_t)((cur_mode + 1U) % (uint8_t)SDBG_MODE_COUNT);
			feedback_mgr_click();
			return true;
		}
		if (in->button == WATCH_BTN_SW1_TOP_RIGHT) {
			if (cur_mode == (uint8_t)SDBG_MODE_ENV_GRAPHS) {
				env_span_idx = (uint8_t)((env_span_idx + 1U) %
							 ARRAY_SIZE(env_spans));
				feedback_mgr_click();
				return true;
			}
			if (cur_mode == (uint8_t)SDBG_MODE_POWER) {
				power_mgr_request_immediate_publish();
				feedback_mgr_click();
				return true;
			}
			/* In BMI mode: force an immediate status refresh */
			sensor_mgr_poll_bmi_now();
			feedback_mgr_click();
			return true;
		}
	}

	return false;
}

static bool sensors_on_event(const struct watch_app_event *evt)
{
	if (evt == NULL) {
		return false;
	}
	return (evt->kind == WATCH_EVT_SENSOR || evt->kind == WATCH_EVT_POWER);
}

WATCH_APP_DEFINE(app_03_sensors,
	.name           = "Sensors",
	.sensor_leases  = WATCH_LEASE_ENV_SLOW,
	.active_tick_ms = 0U,
	.on_enter       = sensors_on_enter,
	.on_exit        = NULL,
	.on_render      = sensors_on_render,
	.on_input       = sensors_on_input,
	.on_event       = sensors_on_event,
);
