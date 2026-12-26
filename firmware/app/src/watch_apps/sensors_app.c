/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Multi-Page Hardware, Sensor, BLE, LED & Buzzer Diagnostic Screen
 */

#include "app_mgr/watch_app.h"
#include "build_info.h"
#include "hal/lpm013m126a.h"
#include "managers/ble_mgr.h"
#include "managers/feedback_mgr.h"
#include "managers/flash_log.h"
#include "managers/power_mgr.h"
#include "managers/sensor_mgr.h"
#include "managers/time_mgr.h"
#include "ui/fonts.h"
#include "ui/gfx.h"

#include <zephyr/kernel.h>
#include <zephyr/sys/util.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

enum sensor_debug_mode {
	SDBG_MODE_BMI_LOG = 0,
	SDBG_MODE_ENV_GRAPHS,
	SDBG_MODE_POWER,
	SDBG_MODE_BLE,
	SDBG_MODE_LED,
	SDBG_MODE_BUZZER,
	SDBG_MODE_COMPASS,
	SDBG_MODE_SYSTEM,
	SDBG_MODE_COUNT
};

enum led_debug_focus {
	LED_FOCUS_PAGE       = 0, /* SW_2 / SW_3 scroll between debug pages */
	LED_FOCUS_COLOUR     = 1, /* SW_2 / SW_3 cycle RGB colour presets   */
	LED_FOCUS_BRIGHTNESS = 2, /* SW_2 / SW_3 adjust brightness 0..100%  */
	LED_FOCUS_COUNT      = 3,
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

struct ble_span_cfg {
	uint16_t span_sec;
	const char *badge;
	const char *left_lbl;
	const char *mid_lbl;
};

static const struct ble_span_cfg ble_spans[] = {
	{   30U, "30S", "-30S", "-15S" },
	{  120U, "2M",  "-2M",  "-1M"  },
	{  600U, "10M", "-10M", "-5M"  },
	{ 3600U, "1H",  "-1H",  "-30M" },
};

/* Persisted in RAM across screen switches so returning restores exact view */
static uint8_t cur_mode = (uint8_t)SDBG_MODE_BMI_LOG;
static uint8_t env_span_idx = 1U; /* Default: 1H */
static uint8_t pwr_span_idx = 3U; /* Default: 24H */
static uint8_t ble_span_idx = 0U; /* Default: 30S */
static uint8_t led_focus = (uint8_t)LED_FOCUS_PAGE;

/* Compass hard-iron calibration & smoothed North unit vector state */
static float cmp_mag_min[3] = {  1e6f,  1e6f,  1e6f };
static float cmp_mag_max[3] = { -1e6f, -1e6f, -1e6f };
static float cmp_mag_off[3] = {  0.0f,  0.0f,  0.0f };
static bool cmp_cal_ready;
static bool cmp_dir_seeded;
static float cmp_dir_x;
static float cmp_dir_y = 1.0f;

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
	gfx_draw_scrollbar(2U, 22U, 148U, cur_mode, (uint16_t)SDBG_MODE_COUNT);
}

static void draw_header(const char *title, const char *badge, uint8_t badge_bg, uint8_t badge_fg)
{
	gfx_fill_rect(0U, 0U, LPM_WIDTH, 18U, LPM_BLACK);
	/* Inset +6 px (~0.78 mm) from left edge to clear ~0.6 mm top-left case corner */
	ui_draw_text(12U, 6U, title, LPM_WHITE, LPM_BLACK, 1U);

	if (badge != NULL && badge[0] != '\0') {
		uint16_t bw = (uint16_t)(ui_text_width(badge, 1U) + 8U);
		uint16_t bx = (uint16_t)(LPM_WIDTH - bw - 4U);

		gfx_fill_rect(bx, 3U, bw, 12U, badge_bg);
		ui_draw_text((uint16_t)(bx + 4U), 6U, badge, badge_fg, badge_bg, 1U);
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

static void snap_int_axis_bounds(float raw_min, float raw_max,
				 int step, int min_span,
				 bool clamp_bounds, int bound_lo, int bound_hi,
				 int *lo_out, int *hi_out)
{
	if (step < 1) {
		step = 1;
	}
	int lo = (int)floorf(raw_min / (float)step) * step;
	int hi = (int)ceilf(raw_max / (float)step) * step;

	/* Widen step if range is large so ticks stay clean */
	if ((hi - lo) > (step * 8)) {
		step *= 2;
		lo = (int)floorf(raw_min / (float)step) * step;
		hi = (int)ceilf(raw_max / (float)step) * step;
	}

	if ((hi - lo) < min_span) {
		int mid = (lo + hi) / 2;

		lo = mid - (min_span / 2);
		hi = lo + min_span;
		/* Snap back onto step grid */
		lo = (lo >= 0) ? ((lo / step) * step) : (((lo - step + 1) / step) * step);
		hi = lo + min_span;
	}

	/* Ensure (hi - lo) is an even multiple of step so midline tick is exact */
	int steps = (hi - lo) / step;

	if ((steps & 1) != 0) {
		hi += step;
	}

	if (clamp_bounds) {
		int span = hi - lo;

		if (hi > bound_hi) {
			hi = bound_hi;
			lo = hi - span;
		}
		if (lo < bound_lo) {
			lo = bound_lo;
			hi = lo + span;
			if (hi > bound_hi) {
				hi = bound_hi;
			}
		}
	}

	*lo_out = lo;
	*hi_out = hi;
}

static void draw_y_axis_labels(uint16_t plot_x, uint16_t y, uint16_t h,
			       int y_lo, int y_hi)
{
	int y_mid = (y_lo + y_hi) / 2;
	int vals[3] = { y_hi, y_mid, y_lo };
	uint16_t ys[3] = {
		y,
		(uint16_t)(y + h / 2U - 3U),
		(uint16_t)(y + h - 7U),
	};

	for (int i = 0; i < 3; i++) {
		char buf[12];

		snprintf(buf, sizeof(buf), "%d", vals[i]);
		uint16_t lw = ui_text_width(buf, 1U);
		uint16_t lx = (plot_x > (uint16_t)(lw + 2U))
			? (uint16_t)(plot_x - lw - 2U)
			: 9U;

		ui_draw_text(lx, ys[i], buf, LPM_BLACK, LPM_WHITE, 1U);
	}
}

static void draw_series_chart(uint16_t x, uint16_t y, uint16_t w, uint16_t h,
			      const float *vals, uint16_t count,
			      int y_lo, int y_hi,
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
		uint16_t ndw = ui_text_width("NO DATA", 1U);

		ui_draw_text((uint16_t)(x + (w - ndw) / 2U), (uint16_t)(y + (h / 2U) - 3U),
			     "NO DATA", LPM_BLACK, LPM_WHITE, 1U);
	} else {
		draw_y_axis_labels(x, y, h, y_lo, y_hi);

		float lo = (float)y_lo;
		float hi = (float)y_hi;

		if (hi <= lo) {
			hi = lo + 1.0f;
		}

		int plot_x0    = (int)x + 3;
		int plot_w     = (int)w - 6;
		int plot_x_end = plot_x0 + plot_w;
		int plot_y0    = (int)y + 3;
		int plot_h     = (int)h - 6;

		uint16_t eff_span = (span->span_min > 0U) ? span->span_min : 15U;
		uint16_t max_intervals = (eff_span <= 15U) ? 15U : 60U;

		int prev_px = plot_x_end;
		int prev_py = plot_y0 + plot_h / 2;

		for (uint16_t i = 0U; i < count; i++) {
			float norm = (vals[i] - lo) / (hi - lo);

			if (norm < 0.0f) {
				norm = 0.0f;
			}
			if (norm > 1.0f) {
				norm = 1.0f;
			}

			uint16_t slots_ago = (uint16_t)(count - 1U - i);
			int px = plot_x_end -
				 (int)lroundf(((float)slots_ago / (float)max_intervals) *
					      (float)plot_w);

			if (px < plot_x0) {
				px = plot_x0;
			}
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
	int t10 = (int)lroundf(snap.temp_c * 10.0f);

	t10 = CLAMP(t10, -400, 1250);
	snprintf(live_t, sizeof(live_t), "%d.%dC", t10 / 10, (t10 < 0 ? -t10 : t10) % 10);

	ui_draw_text(10U, 22U, "TEMP", LPM_RED, LPM_WHITE, 1U);
	ui_draw_text(40U, 22U, live_t, LPM_BLACK, LPM_WHITE, 1U);

	int t_lo = 15;
	int t_hi = 30;

	if (hist.count > 0U) {
		snap_int_axis_bounds(hist.temp_min, hist.temp_max, 1, 4,
				     false, -40, 125, &t_lo, &t_hi);
	}

	draw_series_chart(31U, 32U, 141U, 50U,
			  hist.temp_c, hist.count,
			  t_lo, t_hi,
			  LPM_RED, span);

	/* --- Bottom Chart: Relative Humidity (%RH) --- */
	char live_h[16];
	int hi_now = CLAMP((int)lroundf(snap.rh_pct), 0, 100);

	snprintf(live_h, sizeof(live_h), "%d%%", hi_now);

	ui_draw_text(10U, 97U, "HUMID", LPM_BLUE, LPM_WHITE, 1U);
	ui_draw_text(46U, 97U, live_h, LPM_BLACK, LPM_WHITE, 1U);

	int h_lo = 0;
	int h_hi = 100;

	if (hist.count > 0U) {
		snap_int_axis_bounds(hist.rh_min, hist.rh_max, 5, 10,
				     true, 0, 100, &h_lo, &h_hi);
	}

	draw_series_chart(31U, 107U, 141U, 50U,
			  hist.rh_pct, hist.count,
			  h_lo, h_hi,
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
	const struct env_span_cfg *span = &env_spans[pwr_span_idx % ARRAY_SIZE(env_spans)];
	struct watch_power_msg pwr;
	struct sensor_batt_history bhist;

	power_mgr_get_snapshot(&pwr);
	sensor_mgr_get_batt_history(span->span_min, &bhist);

	uint8_t badge_bg = pwr.vbus_present ? LPM_CYAN : LPM_GREEN;

	draw_header("POWER / BATT", chg_short_str(pwr.chg_state), badge_bg, LPM_BLACK);
	draw_left_scrollbar();

	int soc = CLAMP((int)lroundf(pwr.soc_pct), 0, 100);
	int soh = CLAMP((int)lroundf(pwr.soh_pct), 0, 100);

	/* Top Summary Card (`y = 21..53`): Large SoC% + SoH% + Charge Bar */
	gfx_draw_rect(9U, 21U, 164U, 32U, 1U, LPM_BLACK);

	char soc_buf[12];
	char soh_buf[16];

	snprintf(soc_buf, sizeof(soc_buf), "%d%%", soc);
	snprintf(soh_buf, sizeof(soh_buf), "SOH %d%%", soh);

	ui_draw_text(13U, 29U, soc_buf, LPM_BLACK, LPM_WHITE, 2U);

	uint16_t sw = ui_text_width(soh_buf, 1U);

	ui_draw_text((uint16_t)(169U - sw), 24U, soh_buf, LPM_BLUE, LPM_WHITE, 1U);

	/* Horizontal SoC progress bar inside summary card */
	const uint16_t bar_x = 76U;
	const uint16_t bar_y = 37U;
	const uint16_t bar_w = 92U;
	const uint16_t bar_h = 11U;

	gfx_draw_rect(bar_x, bar_y, bar_w, bar_h, 1U, LPM_BLACK);
	uint16_t fill_w = (uint16_t)(((uint32_t)(bar_w - 4U) * (uint32_t)soc) / 100U);
	uint8_t fill_col = (soc <= 15) ? LPM_RED : (pwr.vbus_present ? LPM_CYAN : LPM_GREEN);

	if (fill_w > 0U) {
		gfx_fill_rect((uint16_t)(bar_x + 2U), (uint16_t)(bar_y + 2U),
			      fill_w, (uint16_t)(bar_h - 4U), fill_col);
	}

	/* Compact Electrical & Fuel Gauge Rows (`y = 57, 70, 83`) */
	char vbat_buf[24];
	char est_buf[24];

	int v_mv = CLAMP((int)lroundf(pwr.vbat_v * 1000.0f), 0, 9999);

	snprintf(vbat_buf, sizeof(vbat_buf), "%d.%02d V", v_mv / 1000, (v_mv % 1000) / 10);

	draw_kv_row(57U, "VBAT", vbat_buf, LPM_BLACK);
	draw_kv_row(70U, "CHARGER", chg_long_str(pwr.chg_state), LPM_BLACK);

	if (pwr.vbus_present && pwr.ttf_min >= 0) {
		int mins = CLAMP((int)pwr.ttf_min, 0, 99999);

		snprintf(est_buf, sizeof(est_buf), "%dh %02dm", mins / 60, mins % 60);
		draw_kv_row(83U, "TIME FULL", est_buf, LPM_BLUE);
	} else if (!pwr.vbus_present && pwr.tte_min >= 0) {
		int mins = CLAMP((int)pwr.tte_min, 0, 99999);

		snprintf(est_buf, sizeof(est_buf), "%dh %02dm", mins / 60, mins % 60);
		draw_kv_row(83U, "TIME LEFT", est_buf, LPM_BLACK);
	} else {
		draw_kv_row(83U, pwr.vbus_present ? "TIME FULL" : "TIME LEFT", "---", LPM_BLACK);
	}

	/* Battery % History Chart Header (`y = 97..107`) */
	ui_draw_text(10U, 99U, "BATT %", LPM_RED, LPM_WHITE, 1U);

	/* Yellow timescale badge (`15M`, `1H`, `6H`, `24H`) cycled via Top-Right SW_1 */
	uint16_t sbw = (uint16_t)(ui_text_width(span->badge, 1U) + 6U);

	gfx_fill_rect(52U, 97U, sbw, 11U, LPM_YELLOW);
	gfx_draw_rect(52U, 97U, sbw, 11U, 1U, LPM_BLACK);
	ui_draw_text(55U, 99U, span->badge, LPM_BLACK, LPM_YELLOW, 1U);

	int b_lo = 0;
	int b_hi = 100;

	if (bhist.count > 0U) {
		snap_int_axis_bounds(bhist.soc_min, bhist.soc_max, 5, 10,
				     true, 0, 100, &b_lo, &b_hi);
	}

	/* Battery % Chart (`x = 31..171`, `y = 109..162`, Y-axis ticks on left, red line) */
	draw_series_chart(31U, 109U, 141U, 54U,
			  bhist.soc_pct, bhist.count,
			  b_lo, b_hi,
			  LPM_RED, span);
}

static void format_bytes_short(uint32_t bytes, char *out, size_t cap)
{
	if (bytes >= (1024U * 1024U)) {
		uint32_t mb10 = (uint32_t)(((uint64_t)bytes * 10ULL) / (1024ULL * 1024ULL));

		snprintf(out, cap, "%u.%uM", (unsigned int)(mb10 / 10U),
			 (unsigned int)(mb10 % 10U));
	} else if (bytes >= 1024U) {
		uint32_t kb10 = (uint32_t)(((uint64_t)bytes * 10ULL) / 1024ULL);

		if (kb10 >= 1000U) {
			snprintf(out, cap, "%uK", (unsigned int)(kb10 / 10U));
		} else {
			snprintf(out, cap, "%u.%uK", (unsigned int)(kb10 / 10U),
				 (unsigned int)(kb10 % 10U));
		}
	} else {
		snprintf(out, cap, "%uB", (unsigned int)bytes);
	}
}

static void format_kb_short(uint32_t kb, char *out, size_t cap)
{
	if (kb >= 1024U) {
		uint32_t mb10 = (kb * 10U) / 1024U;

		if ((mb10 % 10U) == 0U && kb >= (4U * 1024U)) {
			snprintf(out, cap, "%uM", (unsigned int)(mb10 / 10U));
		} else {
			snprintf(out, cap, "%u.%uM", (unsigned int)(mb10 / 10U),
				 (unsigned int)(mb10 % 10U));
		}
	} else {
		snprintf(out, cap, "%uK", (unsigned int)kb);
	}
}

static void render_system_info(void)
{
	struct flash_log_info fl;

	flash_log_get_info(&fl);

	draw_header("SYSTEM INFO",
		    fl.ready ? "LFS OK" : (fl.mounting ? "MOUNTING" : "NO LFS"),
		    fl.ready ? LPM_GREEN : (fl.mounting ? LPM_YELLOW : LPM_RED),
		    (fl.ready || fl.mounting) ? LPM_BLACK : LPM_WHITE);
	draw_left_scrollbar();

	/* Top Storage Summary Card: LittleFS Partition Usage */
	gfx_draw_rect(9U, 22U, 164U, 34U, 1U, LPM_BLACK);
	ui_draw_text(13U, 25U, "FLASH /LFS", LPM_BLACK, LPM_WHITE, 1U);

	char used_str[12];
	char tot_str[12];
	char usage_hdr[32];
	char pct_str[12];
	uint32_t pct10 = 0U;

	if (fl.ready && fl.fs_total_kb > 0U) {
		format_kb_short(fl.fs_used_kb, used_str, sizeof(used_str));
		format_kb_short(fl.fs_total_kb, tot_str, sizeof(tot_str));
		snprintf(usage_hdr, sizeof(usage_hdr), "%s / %s", used_str, tot_str);
		pct10 = (uint32_t)(((uint64_t)fl.fs_used_kb * 1000ULL) /
				   (uint64_t)fl.fs_total_kb);
		if (pct10 > 1000U) {
			pct10 = 1000U;
		}
		if (pct10 < 100U) {
			snprintf(pct_str, sizeof(pct_str), "%u.%u%%",
				 (unsigned int)(pct10 / 10U), (unsigned int)(pct10 % 10U));
		} else {
			snprintf(pct_str, sizeof(pct_str), "%u%%", (unsigned int)(pct10 / 10U));
		}
	} else {
		snprintf(usage_hdr, sizeof(usage_hdr), fl.mounting ? "MOUNTING..." : "OFFLINE");
		snprintf(pct_str, sizeof(pct_str), "--%%");
	}

	uint16_t uw = ui_text_width(usage_hdr, 1U);

	ui_draw_text((uint16_t)(169U - uw), 25U, usage_hdr,
		     fl.ready ? LPM_BLUE : LPM_RED, LPM_WHITE, 1U);

	const uint16_t bar_x = 13U;
	const uint16_t bar_y = 39U;
	const uint16_t bar_w = 114U;
	const uint16_t bar_h = 11U;

	gfx_draw_rect(bar_x, bar_y, bar_w, bar_h, 1U, LPM_BLACK);
	if (fl.ready && fl.fs_total_kb > 0U && fl.fs_used_kb > 0U) {
		uint16_t inner_w = (uint16_t)(bar_w - 4U);
		uint16_t fill_w = (uint16_t)(((uint64_t)inner_w * (uint64_t)fl.fs_used_kb) /
					     (uint64_t)fl.fs_total_kb);

		if (fill_w < 2U) {
			fill_w = 2U;
		}
		if (fill_w > inner_w) {
			fill_w = inner_w;
		}
		uint8_t fill_col = (pct10 >= 900U) ? LPM_RED
						   : ((pct10 >= 700U) ? LPM_YELLOW : LPM_GREEN);

		gfx_fill_rect((uint16_t)(bar_x + 2U), (uint16_t)(bar_y + 2U),
			      fill_w, (uint16_t)(bar_h - 4U), fill_col);
	}

	uint16_t pw = ui_text_width(pct_str, 1U);

	ui_draw_text((uint16_t)(169U - pw), 41U, pct_str, LPM_BLACK, LPM_WHITE, 1U);

	/* Row 1: Boot instance */
	char boot_buf[16];

	snprintf(boot_buf, sizeof(boot_buf), "#%u", (unsigned int)fl.boot_id);
	draw_kv_row(61U, "BOOT", boot_buf, LPM_BLACK);

	/* Row 2: Uptime */
	int64_t up_ms = k_uptime_get();
	uint32_t up_s = (up_ms > 0LL) ? (uint32_t)(up_ms / 1000LL) : 0U;
	uint32_t days = up_s / 86400U;
	uint32_t hrs  = (up_s % 86400U) / 3600U;
	uint32_t mins = (up_s % 3600U) / 60U;
	uint32_t secs = up_s % 60U;
	char up_buf[20];

	if (days > 0U) {
		snprintf(up_buf, sizeof(up_buf), "%uD %02uH %02uM",
			 (unsigned int)days, (unsigned int)hrs, (unsigned int)mins);
	} else if (hrs > 0U) {
		snprintf(up_buf, sizeof(up_buf), "%uH %02uM %02uS",
			 (unsigned int)hrs, (unsigned int)mins, (unsigned int)secs);
	} else {
		snprintf(up_buf, sizeof(up_buf), "%uM %02uS",
			 (unsigned int)mins, (unsigned int)secs);
	}
	draw_kv_row(75U, "UPTIME", up_buf, LPM_BLACK);

	/* Row 3: Wall-clock Time Source + UTC offset */
	enum watch_time_source tsrc = time_mgr_get_source();
	int16_t tz_m = time_mgr_get_tz_offset_min();
	int tz_abs = (tz_m < 0) ? -tz_m : tz_m;
	const char *src_name = "UNSET";
	uint8_t src_col = LPM_RED;

	if (tsrc == WATCH_TIME_SRC_BLE) {
		src_name = "BLE";
		src_col = LPM_BLUE;
	} else if (tsrc == WATCH_TIME_SRC_RTC) {
		src_name = "RTC";
		src_col = LPM_BLUE;
	} else if (tsrc == WATCH_TIME_SRC_MANUAL) {
		src_name = "MANUAL";
		src_col = LPM_BLACK;
	}

	char tsrc_buf[24];

	if ((tz_abs % 60) == 0) {
		snprintf(tsrc_buf, sizeof(tsrc_buf), "%s (UTC%c%d)",
			 src_name, (tz_m < 0) ? '-' : '+', tz_abs / 60);
	} else {
		snprintf(tsrc_buf, sizeof(tsrc_buf), "%s (UTC%c%d:%02d)",
			 src_name, (tz_m < 0) ? '-' : '+', tz_abs / 60, tz_abs % 60);
	}
	draw_kv_row(89U, "TIME SRC", tsrc_buf, src_col);

	/* Row 4: Firmware git hash */
	draw_kv_row(103U, "FW HASH", build_info_git_hash(), LPM_BLUE);

	/* Row 5: Firmware build time */
	draw_kv_row(117U, "BUILT", build_info_build_time(), LPM_BLACK);

	/* Row 6: Log files count + total log bytes */
	char sz_buf[12];
	char files_buf[32];

	if (fl.ready) {
		format_bytes_short(fl.total_log_bytes + fl.buffered_bytes, sz_buf, sizeof(sz_buf));
		snprintf(files_buf, sizeof(files_buf), "%u HSSF (%s)",
			 (unsigned int)fl.file_count, sz_buf);
	} else {
		snprintf(files_buf, sizeof(files_buf), "---");
	}
	draw_kv_row(131U, "FILES", files_buf, LPM_BLACK);

	/* Bottom line: HSSF RAM write buffer + active segment record count */
	char foot_buf[32];

	snprintf(foot_buf, sizeof(foot_buf), "BUF:%uB  REC:%u",
		 (unsigned int)fl.buffered_bytes, (unsigned int)fl.record_count);
	ui_draw_text(12U, 150U, foot_buf, LPM_BLACK, LPM_WHITE, 1U);
}

static void draw_rssi_bars(uint16_t x, uint16_t y, int8_t rssi_dbm, bool connected)
{
	int bars = 0;
	uint8_t bar_col = LPM_GREEN;

	if (connected && rssi_dbm > -120) {
		if (rssi_dbm >= -55) {
			bars = 5;
			bar_col = LPM_GREEN;
		} else if (rssi_dbm >= -65) {
			bars = 4;
			bar_col = LPM_GREEN;
		} else if (rssi_dbm >= -75) {
			bars = 3;
			bar_col = LPM_YELLOW;
		} else if (rssi_dbm >= -85) {
			bars = 2;
			bar_col = LPM_YELLOW;
		} else {
			bars = 1;
			bar_col = LPM_RED;
		}
	}

	for (int i = 0; i < 5; i++) {
		uint16_t bh = (uint16_t)(2 + i * 2);
		uint16_t bx = (uint16_t)(x + i * 4);
		uint16_t by = (uint16_t)(y + 10U - bh);

		if (i < bars) {
			gfx_fill_rect(bx, by, 3U, bh, bar_col);
		} else {
			gfx_draw_hline(bx, (uint16_t)(y + 9U), 3U, LPM_BLACK);
		}
	}
}

static void render_ble_debug(void)
{
	const struct ble_span_cfg *span = &ble_spans[ble_span_idx % ARRAY_SIZE(ble_spans)];
	struct ble_link_debug_state bd;

	ble_mgr_get_link_debug(span->span_sec, &bd);

	bool connected = (bd.state == WATCH_BLE_STATE_CONNECTED);
	uint8_t badge_bg = LPM_RED;
	uint8_t badge_fg = LPM_WHITE;

	if (bd.state == WATCH_BLE_STATE_CONNECTED) {
		badge_bg = LPM_GREEN;
		badge_fg = LPM_BLACK;
	} else if (bd.state == WATCH_BLE_STATE_ADVERTISING) {
		badge_bg = LPM_YELLOW;
		badge_fg = LPM_BLACK;
	} else if (bd.state == WATCH_BLE_STATE_ON) {
		badge_bg = LPM_CYAN;
		badge_fg = LPM_BLACK;
	}

	draw_header("BLE LINK", ble_mgr_state_short_str(bd.state), badge_bg, badge_fg);
	draw_left_scrollbar();

	/* Top Connection Telemetry Card (`x = 9..172`, `y = 21..83`, 164x62 px) */
	gfx_draw_rect(9U, 21U, 164U, 62U, 1U, LPM_BLACK);

	ui_draw_text(13U, 25U, "RSSI", LPM_BLACK, LPM_WHITE, 1U);
	draw_rssi_bars(41U, 23U, bd.cur_rssi_dbm, connected);

	char rssi_big[16];
	uint8_t rssi_col = LPM_BLACK;

	if (connected && bd.cur_rssi_dbm > -120) {
		snprintf(rssi_big, sizeof(rssi_big), "%d", (int)bd.cur_rssi_dbm);
		if (bd.cur_rssi_dbm < -80) {
			rssi_col = LPM_RED;
		}
	} else {
		snprintf(rssi_big, sizeof(rssi_big), "---");
	}
	ui_draw_text(13U, 36U, rssi_big, rssi_col, LPM_WHITE, 2U);
	uint16_t rw_big = ui_text_width(rssi_big, 2U);

	ui_draw_text((uint16_t)(15U + rw_big), 43U, "DBM", LPM_BLACK, LPM_WHITE, 1U);

	/* Right side of card: TX Power + Connection Interval/Latency or Adv Gear */
	char tx_str[20];
	char int_str[24];
	char lat_str[24];

	snprintf(tx_str, sizeof(tx_str), "TX:%+dDBM %s",
		 (int)bd.tx_pwr_dbm,
		 bd.fast_gear ? "USB" : (bd.night_gear ? "NGT" : "LP"));
	ui_draw_text((uint16_t)(169U - ui_text_width(tx_str, 1U)), 25U,
		     tx_str, LPM_BLUE, LPM_WHITE, 1U);

	if (connected && bd.interval_1p25ms > 0U) {
		uint32_t int_ms10 = ((uint32_t)bd.interval_1p25ms * 25U) / 2U;
		uint32_t tmo_s10 = (uint32_t)bd.timeout_10ms / 10U;

		snprintf(int_str, sizeof(int_str), "INT:%u.%uMS",
			 (unsigned int)(int_ms10 / 10U), (unsigned int)(int_ms10 % 10U));
		snprintf(lat_str, sizeof(lat_str), "LAT:%u TMO:%uS",
			 (unsigned int)bd.latency, (unsigned int)(tmo_s10 / 10U));
	} else if (bd.state == WATCH_BLE_STATE_ADVERTISING) {
		snprintf(int_str, sizeof(int_str), "ADV:%s",
			 bd.fast_gear ? "125MS" : (bd.night_gear ? "1750MS" : "625MS"));
		snprintf(lat_str, sizeof(lat_str), "CONNS:#%u",
			 (unsigned int)bd.conn_count);
	} else {
		snprintf(int_str, sizeof(int_str), "MODE:%s",
			 ble_mgr_mode_str(bd.mode));
		snprintf(lat_str, sizeof(lat_str), "CONNS:#%u",
			 (unsigned int)bd.conn_count);
	}

	ui_draw_text((uint16_t)(169U - ui_text_width(int_str, 1U)), 35U,
		     int_str, LPM_BLACK, LPM_WHITE, 1U);
	ui_draw_text((uint16_t)(169U - ui_text_width(lat_str, 1U)), 45U,
		     lat_str, LPM_BLACK, LPM_WHITE, 1U);

	gfx_draw_hline(10U, 55U, 162U, LPM_BLACK);

	/* Peer MAC Address row (`y = 58`) */
	ui_draw_text(13U, 58U, "PEER", LPM_BLACK, LPM_WHITE, 1U);
	ui_draw_text((uint16_t)(169U - ui_text_width(bd.peer_addr, 1U)), 58U,
		     bd.peer_addr, LPM_BLUE, LPM_WHITE, 1U);

	/* Link session / duration row (`y = 70`) */
	char sess_str[28];

	if (connected) {
		uint32_t m = bd.conn_duration_s / 60U;
		uint32_t s = bd.conn_duration_s % 60U;

		snprintf(sess_str, sizeof(sess_str), "CON #%u (%02uM %02uS)",
			 (unsigned int)bd.conn_count, (unsigned int)m, (unsigned int)s);
	} else {
		snprintf(sess_str, sizeof(sess_str), "%s (CON #%u)",
			 (bd.state == WATCH_BLE_STATE_ADVERTISING) ? "SCANNING" : "IDLE",
			 (unsigned int)bd.conn_count);
	}
	ui_draw_text(13U, 70U, "LINK", LPM_BLACK, LPM_WHITE, 1U);
	ui_draw_text((uint16_t)(169U - ui_text_width(sess_str, 1U)), 70U,
		     sess_str, LPM_BLACK, LPM_WHITE, 1U);

	/* --- Bottom Live Connection Strength Chart (`y = 85..173`) --- */
	ui_draw_text(10U, 87U, "STRENGTH", LPM_BLUE, LPM_WHITE, 1U);

	/* Yellow timescale badge (`30S`, `2M`, `10M`, `1H`) cycled via Top-Right SW_1 */
	uint16_t sbw = (uint16_t)(ui_text_width(span->badge, 1U) + 6U);

	gfx_fill_rect(63U, 85U, sbw, 11U, LPM_YELLOW);
	gfx_draw_rect(63U, 85U, sbw, 11U, 1U, LPM_BLACK);
	ui_draw_text(66U, 87U, span->badge, LPM_BLACK, LPM_YELLOW, 1U);

	const uint16_t cx = 35U;
	const uint16_t cy = 97U;
	const uint16_t cw = 137U;
	const uint16_t ch = 64U;

	gfx_draw_rect(cx, cy, cw, ch, 1U, LPM_BLACK);

	/* Dotted horizontal reference lines at 25%, 50%, 75% */
	for (uint16_t g = 1U; g <= 3U; g++) {
		uint16_t gy = (uint16_t)(cy + (ch * g) / 4U);

		for (uint16_t dx = (uint16_t)(cx + 3U); dx < (uint16_t)(cx + cw - 2U); dx += 4U) {
			lpm_fb_set_pixel(dx, gy, LPM_BLACK);
		}
	}

	if (bd.hist_count == 0U || bd.min_rssi_dbm <= -120) {
		const char *msg = connected ? "SAMPLING..." : "NO ACTIVE LINK";
		uint16_t mw = ui_text_width(msg, 1U);

		ui_draw_text((uint16_t)(cx + (cw - mw) / 2U),
			     (uint16_t)(cy + ch / 2U - 3U),
			     msg, LPM_BLACK, LPM_WHITE, 1U);
	} else {
		int y_lo = -90;
		int y_hi = -50;

		snap_int_axis_bounds((float)bd.min_rssi_dbm, (float)bd.max_rssi_dbm,
				     5, 20, true, -110, -20, &y_lo, &y_hi);
		draw_y_axis_labels(cx, cy, ch, y_lo, y_hi);

		float lo = (float)y_lo;
		float hi = (float)y_hi;

		int plot_x0    = (int)cx + 3;
		int plot_w     = (int)cw - 6;
		int plot_x_end = plot_x0 + plot_w;
		int plot_y0    = (int)cy + 3;
		int plot_h     = (int)ch - 6;

		int prev_px = -1;
		int prev_py = -1;

		for (uint8_t i = 0U; i < bd.hist_count; i++) {
			int8_t v = bd.rssi_hist[i];

			if (v <= -120) {
				prev_px = -1;
				continue;
			}

			float norm = ((float)v - lo) / (hi - lo);

			if (norm < 0.0f) {
				norm = 0.0f;
			}
			if (norm > 1.0f) {
				norm = 1.0f;
			}

			uint8_t slots_ago = (uint8_t)(bd.hist_count - 1U - i);
			int px = plot_x_end -
				 (int)lroundf(((float)slots_ago / 60.0f) * (float)plot_w);

			if (px < plot_x0) {
				px = plot_x0;
			}
			int py = plot_y0 + plot_h - (int)lroundf(norm * (float)plot_h);

			if (prev_px >= 0) {
				lpm_fb_draw_line_thick((int16_t)prev_px, (int16_t)prev_py,
						       (int16_t)px, (int16_t)py, LPM_BLUE);
			}
			prev_px = px;
			prev_py = py;
		}

		if (prev_px >= 0) {
			gfx_fill_rect((uint16_t)(prev_px - 1), (uint16_t)(prev_py - 1),
				      3U, 3U, LPM_BLACK);
		}
	}

	/* Bottom X-axis labels (`y = 163`) */
	ui_draw_text(cx, 163U, span->left_lbl, LPM_BLACK, LPM_WHITE, 1U);
	uint16_t mw = ui_text_width(span->mid_lbl, 1U);

	ui_draw_text((uint16_t)(cx + (cw - mw) / 2U), 163U, span->mid_lbl, LPM_BLACK, LPM_WHITE, 1U);
	uint16_t nw = ui_text_width("NOW", 1U);

	ui_draw_text((uint16_t)(cx + cw - nw), 163U, "NOW", LPM_BLACK, LPM_WHITE, 1U);
}

static void render_led_colour_card(const struct watch_led_debug_state *st, bool focused)
{
	const uint16_t cx = 8U;
	const uint16_t cy = 21U;
	const uint16_t cw = 162U;
	const uint16_t ch = 65U;
	char idx_buf[12];

	gfx_fill_chamfer_box(cx, cy, cw, ch, LPM_WHITE, LPM_BLACK);

	/* Card Header (`y = 22..37`) */
	if (focused) {
		gfx_fill_rect((uint16_t)(cx + 1U), (uint16_t)(cy + 1U),
			      (uint16_t)(cw - 2U), 16U, LPM_BLACK);
		gfx_fill_rect((uint16_t)(cx + 3U), (uint16_t)(cy + 3U),
			      3U, 12U, LPM_YELLOW);
		ui_draw_text((uint16_t)(cx + 10U), (uint16_t)(cy + 5U),
			     "COLOUR PICKER", LPM_WHITE, LPM_BLACK, 1U);
	} else {
		gfx_draw_hline((uint16_t)(cx + 1U), (uint16_t)(cy + 16U),
			       (uint16_t)(cw - 2U), LPM_BLACK);
		ui_draw_text((uint16_t)(cx + 6U), (uint16_t)(cy + 5U),
			     "COLOUR PICKER", LPM_BLACK, LPM_WHITE, 1U);
	}

	snprintf(idx_buf, sizeof(idx_buf), "%u/%u",
		 (unsigned int)(st->color_idx + 1U),
		 (unsigned int)WATCH_LED_COLOR_COUNT);
	uint16_t idx_w = ui_text_width(idx_buf, 1U);

	ui_draw_text((uint16_t)(cx + cw - idx_w - 6U), (uint16_t)(cy + 5U),
		     idx_buf,
		     focused ? LPM_YELLOW : LPM_BLACK,
		     focused ? LPM_BLACK : LPM_WHITE, 1U);

	/* Selected Colour Swatch + 2x Name (`y = 42..56`) */
	gfx_fill_rect((uint16_t)(cx + 6U), (uint16_t)(cy + 21U),
		      16U, 15U, st->preview_lpm_color);
	gfx_draw_rect((uint16_t)(cx + 6U), (uint16_t)(cy + 21U),
		      16U, 15U, 1U, LPM_BLACK);

	ui_draw_text_compact2x((uint16_t)(cx + 27U), (uint16_t)(cy + 21U),
			       st->color_name, LPM_BLACK, LPM_WHITE);

	/* 12-Cell Palette Strip (`y = 65..77`) */
	for (uint8_t i = 0U; i < WATCH_LED_COLOR_COUNT; i++) {
		uint16_t sx = (uint16_t)(cx + 5U + (uint16_t)i * 13U);
		uint16_t sy = (uint16_t)(cy + 44U);
		uint8_t sw_col = feedback_mgr_color_preset_lpm(i);

		gfx_fill_rect(sx, sy, 11U, 11U, sw_col);
		gfx_draw_rect(sx, sy, 11U, 11U, 1U, LPM_BLACK);

		if (i == st->color_idx) {
			gfx_draw_rect((uint16_t)(sx - 1U), (uint16_t)(sy - 2U),
				      13U, 15U, 1U, LPM_BLACK);
			gfx_fill_rect((uint16_t)(sx + 3U), (uint16_t)(sy - 4U),
				      5U, 2U, LPM_BLACK);
		}
	}
}

static void render_led_brightness_card(const struct watch_led_debug_state *st, bool focused)
{
	const uint16_t cx = 8U;
	const uint16_t cy = 89U;
	const uint16_t cw = 162U;
	const uint16_t ch = 63U;
	char step_buf[16];
	char pct_buf[16];
	char raw_buf[20];

	gfx_fill_chamfer_box(cx, cy, cw, ch, LPM_WHITE, LPM_BLACK);

	/* Card Header (`y = 90..105`) */
	if (focused) {
		gfx_fill_rect((uint16_t)(cx + 1U), (uint16_t)(cy + 1U),
			      (uint16_t)(cw - 2U), 16U, LPM_BLACK);
		gfx_fill_rect((uint16_t)(cx + 3U), (uint16_t)(cy + 3U),
			      3U, 12U, LPM_YELLOW);
		ui_draw_text((uint16_t)(cx + 10U), (uint16_t)(cy + 5U),
			     "BRIGHTNESS", LPM_WHITE, LPM_BLACK, 1U);
	} else {
		gfx_draw_hline((uint16_t)(cx + 1U), (uint16_t)(cy + 16U),
			       (uint16_t)(cw - 2U), LPM_BLACK);
		ui_draw_text((uint16_t)(cx + 6U), (uint16_t)(cy + 5U),
			     "BRIGHTNESS", LPM_BLACK, LPM_WHITE, 1U);
	}

	snprintf(step_buf, sizeof(step_buf), "%u/%u",
		 (unsigned int)st->bri_idx,
		 (unsigned int)(WATCH_LED_BRI_STEPS - 1U));
	uint16_t step_w = ui_text_width(step_buf, 1U);

	ui_draw_text((uint16_t)(cx + cw - step_w - 6U), (uint16_t)(cy + 5U),
		     step_buf,
		     focused ? LPM_YELLOW : LPM_BLACK,
		     focused ? LPM_BLACK : LPM_WHITE, 1U);

	/* Percentage (`compact2x`) + Raw 0..255 PWM Value (`y = 110..124`) */
	snprintf(pct_buf, sizeof(pct_buf), "%u%%", (unsigned int)st->bri_pct);
	ui_draw_text_compact2x((uint16_t)(cx + 8U), (uint16_t)(cy + 21U),
			       pct_buf, LPM_BLACK, LPM_WHITE);

	snprintf(raw_buf, sizeof(raw_buf), "PWM %3u/255", (unsigned int)st->bri_raw);
	uint16_t raw_w = ui_text_width(raw_buf, 1U);

	ui_draw_text((uint16_t)(cx + cw - raw_w - 8U), (uint16_t)(cy + 25U),
		     raw_buf, LPM_BLACK, LPM_WHITE, 1U);

	/* 15-Segment Brightness Bar (`y = 131..144`) */
	uint8_t fill_col = (st->preview_lpm_color == LPM_WHITE)
		? LPM_YELLOW
		: st->preview_lpm_color;

	for (uint8_t seg = 1U; seg < WATCH_LED_BRI_STEPS; seg++) {
		uint16_t bx = (uint16_t)(cx + 6U + (uint16_t)(seg - 1U) * 10U);
		uint16_t by = (uint16_t)(cy + 42U);
		bool active = (seg <= st->bri_idx);

		gfx_fill_rect(bx, by, 9U, 13U, active ? fill_col : LPM_WHITE);
		gfx_draw_rect(bx, by, 9U, 13U, 1U, LPM_BLACK);
	}
}

static void render_led_debug(void)
{
	struct watch_led_debug_state st;
	char rgb_buf[28];

	feedback_mgr_get_led_debug_state(&st);

	const char *badge_str = (led_focus == (uint8_t)LED_FOCUS_COLOUR) ? "COLOUR" :
				(led_focus == (uint8_t)LED_FOCUS_BRIGHTNESS) ? "BRIGHT" :
				"EDIT";
	uint8_t badge_bg = (led_focus == (uint8_t)LED_FOCUS_PAGE) ? LPM_CYAN : LPM_YELLOW;

	draw_header("LED / RGB", badge_str, badge_bg, LPM_BLACK);
	draw_left_scrollbar();

	render_led_colour_card(&st, led_focus == (uint8_t)LED_FOCUS_COLOUR);
	render_led_brightness_card(&st, led_focus == (uint8_t)LED_FOCUS_BRIGHTNESS);

	/* Bottom Live Scaled RGB Byte Readout (`y = 158..168`) */
	snprintf(rgb_buf, sizeof(rgb_buf), "R:%3u  G:%3u  B:%3u",
		 (unsigned int)st.r0, (unsigned int)st.g0, (unsigned int)st.b0);
	uint16_t rgb_w = ui_text_width(rgb_buf, 1U);

	ui_draw_text((uint16_t)(8U + (162U - rgb_w) / 2U), 159U,
		     rgb_buf, LPM_BLACK, LPM_WHITE, 1U);
}

static void render_buzzer_debug(void)
{
	struct watch_buzzer_debug_state st;
	char freq_buf[16];
	char info_buf[32];

	feedback_mgr_get_buzzer_debug_state(&st);

	const char *badge_str = st.active ? "ON" : "OFF";
	uint8_t badge_bg = st.active ? LPM_GREEN : LPM_CYAN;

	draw_header("BUZZER TUNER", badge_str, badge_bg, LPM_BLACK);
	draw_left_scrollbar();

	/* Card 1: Live Frequency Readout (`x = 8..169`, `y = 21..95`, `162x75` px) */
	const uint16_t cx = 8U;
	const uint16_t cy = 21U;
	const uint16_t cw = 162U;
	const uint16_t ch = 75U;

	gfx_fill_chamfer_box(cx, cy, cw, ch, LPM_WHITE, LPM_BLACK);

	const char *hdr_title = st.active ? "BUZZER ON (50%)" : "BUZZER STOPPED";

	if (st.active) {
		gfx_fill_rect((uint16_t)(cx + 1U), (uint16_t)(cy + 1U),
			      (uint16_t)(cw - 2U), 16U, LPM_BLACK);
		gfx_fill_rect((uint16_t)(cx + 3U), (uint16_t)(cy + 3U),
			      3U, 12U, LPM_GREEN);
		ui_draw_text((uint16_t)(cx + 10U), (uint16_t)(cy + 5U),
			     hdr_title, LPM_WHITE, LPM_BLACK, 1U);
	} else {
		gfx_draw_hline((uint16_t)(cx + 1U), (uint16_t)(cy + 16U),
			       (uint16_t)(cw - 2U), LPM_BLACK);
		ui_draw_text((uint16_t)(cx + 6U), (uint16_t)(cy + 5U),
			     hdr_title, LPM_BLACK, LPM_WHITE, 1U);
	}

	uint16_t step_w = ui_text_width("25HZ", 1U);

	ui_draw_text((uint16_t)(cx + cw - step_w - 6U), (uint16_t)(cy + 5U),
		     "25HZ",
		     st.active ? LPM_YELLOW : LPM_BLACK,
		     st.active ? LPM_BLACK : LPM_WHITE, 1U);

	/* Giant 3x Frequency Number + 2x "HZ" (`y = 44..65`) */
	snprintf(freq_buf, sizeof(freq_buf), "%u", (unsigned int)st.freq_hz);
	uint16_t num_w = ui_text_width(freq_buf, 3U);
	uint16_t unit_w = ui_text_width_compact2x("HZ");
	uint16_t total_fw = (uint16_t)(num_w + 6U + unit_w);
	uint16_t fx = (uint16_t)(cx + (cw - total_fw) / 2U);

	ui_draw_text(fx, (uint16_t)(cy + 23U), freq_buf, LPM_BLACK, LPM_WHITE, 3U);
	ui_draw_text_compact2x((uint16_t)(fx + num_w + 6U), (uint16_t)(cy + 30U),
			       "HZ", LPM_BLACK, LPM_WHITE);

	/* PWM Period & Step Size Sub-Caption (`y = 79..87`) */
	uint32_t period_us = (st.freq_hz > 0U) ? (1000000U / (uint32_t)st.freq_hz) : 0U;

	snprintf(info_buf, sizeof(info_buf), "T:%3uUS   STEP:+/-%uHZ",
		 (unsigned int)period_us, (unsigned int)st.step_hz);
	uint16_t info_w = ui_text_width(info_buf, 1U);

	ui_draw_text((uint16_t)(cx + (cw - info_w) / 2U), (uint16_t)(cy + 59U),
		     info_buf, LPM_BLACK, LPM_WHITE, 1U);

	/* Card 2: 1.0k..8.0k Hz Scale Bar (`x = 8..169`, `y = 100..169`, `162x70` px) */
	const uint16_t sx = 8U;
	const uint16_t sy = 100U;
	const uint16_t sw = 162U;
	const uint16_t sh = 69U;

	gfx_fill_chamfer_box(sx, sy, sw, sh, LPM_WHITE, LPM_BLACK);

	/* Scale Labels (`1.0K`, `4.5K`, `8.0K`) */
	ui_draw_text((uint16_t)(sx + 6U), (uint16_t)(sy + 6U),
		     "1.0K", LPM_BLACK, LPM_WHITE, 1U);
	uint16_t mid_w = ui_text_width("4.5K", 1U);

	ui_draw_text((uint16_t)(sx + (sw - mid_w) / 2U), (uint16_t)(sy + 6U),
		     "4.5K", LPM_BLACK, LPM_WHITE, 1U);
	uint16_t hi_w = ui_text_width("8.0K", 1U);

	ui_draw_text((uint16_t)(sx + sw - hi_w - 6U), (uint16_t)(sy + 6U),
		     "8.0K", LPM_BLACK, LPM_WHITE, 1U);

	/* Frequency Slider Track (`x = 14..163`, `w = 150`, `y = 118..132`, `h = 15`) */
	const uint16_t bx = (uint16_t)(sx + 6U);
	const uint16_t by = (uint16_t)(sy + 18U);
	const uint16_t bw = 150U;
	const uint16_t bh = 15U;
	const uint32_t span_hz = (uint32_t)(st.max_freq_hz - st.min_freq_hz);

	uint16_t clamped_f = (st.freq_hz < st.min_freq_hz) ? st.min_freq_hz :
			     (st.freq_hz > st.max_freq_hz) ? st.max_freq_hz : st.freq_hz;
	uint16_t cur_dx = (span_hz > 0U)
		? (uint16_t)(((uint32_t)(clamped_f - st.min_freq_hz) * (uint32_t)(bw - 4U)) / span_hz)
		: 0U;

	if (cur_dx > 0U) {
		gfx_fill_rect((uint16_t)(bx + 2U), (uint16_t)(by + 3U),
			      cur_dx, (uint16_t)(bh - 6U),
			      st.active ? LPM_GREEN : LPM_CYAN);
	}
	gfx_draw_rect(bx, by, bw, bh, 1U, LPM_BLACK);

	/* Vertical frequency needle marker */
	uint16_t needle_x = (uint16_t)(bx + 1U + cur_dx);

	gfx_fill_rect(needle_x, (uint16_t)(by - 2U), 3U, (uint16_t)(bh + 4U), LPM_BLACK);

	const char *act1 = st.active ? "SW1: STOP BUZZER" : "SW1: START BUZZER";
	uint16_t act1_w = ui_text_width(act1, 1U);

	ui_draw_text((uint16_t)(sx + (sw - act1_w) / 2U), (uint16_t)(sy + 41U),
		     act1, LPM_BLACK, LPM_WHITE, 1U);

	const char *act2 = st.active ? "LEFT: +/-25HZ (HOLD FAST)"
				     : "LEFT: SCROLL DEBUG PAGES";
	uint16_t act2_w = ui_text_width(act2, 1U);

	ui_draw_text((uint16_t)(sx + (sw - act2_w) / 2U), (uint16_t)(sy + 54U),
		     act2, LPM_BLACK, LPM_WHITE, 1U);
}

static void reset_compass_cal(void)
{
	for (int k = 0; k < 3; k++) {
		cmp_mag_min[k] =  1e6f;
		cmp_mag_max[k] = -1e6f;
		cmp_mag_off[k] =  0.0f;
	}
	cmp_cal_ready = false;
	cmp_dir_seeded = false;
}

static void draw_circle_ring(int16_t cx, int16_t cy, int16_t r_outer, int16_t r_inner,
			     uint8_t color)
{
	int32_t ro2 = (int32_t)r_outer * (int32_t)r_outer;
	int32_t ri2 = (int32_t)r_inner * (int32_t)r_inner;

	for (int16_t dy = -r_outer; dy <= r_outer; dy++) {
		int16_t py = (int16_t)(cy + dy);

		if (py < 0 || py >= (int16_t)LPM_HEIGHT) {
			continue;
		}
		int32_t dy2 = (int32_t)dy * (int32_t)dy;

		for (int16_t dx = -r_outer; dx <= r_outer; dx++) {
			int32_t d2 = (int32_t)dx * (int32_t)dx + dy2;

			if (d2 <= ro2 && d2 >= ri2) {
				int16_t px = (int16_t)(cx + dx);

				if (px >= 0 && px < (int16_t)LPM_WIDTH) {
					lpm_fb_set_pixel((uint16_t)px, (uint16_t)py, color);
				}
			}
		}
	}
}

static void fill_circle_disc(int16_t cx, int16_t cy, int16_t r, uint8_t color)
{
	draw_circle_ring(cx, cy, r, 0, color);
}

static const char *cardinal_from_deg(int deg)
{
	static const char *const dirs[8] = {
		"N", "NE", "E", "SE", "S", "SW", "W", "NW"
	};
	int idx = ((deg + 22) / 45) & 7;

	return dirs[idx];
}

static void render_compass_debug(void)
{
	struct imu_9dof_sample s;
	float mx = 0.0f, my = 25.0f, mz = 0.0f;
	float ax = 0.0f, ay = 0.0f, az = 9.81f;
	float field_ut = 0.0f;
	bool valid = false;

	if (sensor_mgr_read_9dof_fast(&s) == 0 && s.mag_valid) {
		valid = true;
		ax = s.ax_ms2;
		ay = s.ay_ms2;
		az = s.az_ms2;

		float raw_m[3] = { s.mx_ut, s.my_ut, s.mz_ut };
		float raw_norm_sq = raw_m[0] * raw_m[0] +
				    raw_m[1] * raw_m[1] +
				    raw_m[2] * raw_m[2];

		if (raw_norm_sq > 25.0f && raw_norm_sq < 1440000.0f) {
			for (int k = 0; k < 3; k++) {
				if (raw_m[k] < cmp_mag_min[k]) {
					cmp_mag_min[k] = raw_m[k];
				}
				if (raw_m[k] > cmp_mag_max[k]) {
					cmp_mag_max[k] = raw_m[k];
				}
			}
			/* Lock hard-iron offset once X & Y have swept a >= 25 uT circle */
			if ((cmp_mag_max[0] - cmp_mag_min[0]) >= 25.0f &&
			    (cmp_mag_max[1] - cmp_mag_min[1]) >= 25.0f) {
				cmp_mag_off[0] = 0.5f * (cmp_mag_min[0] + cmp_mag_max[0]);
				cmp_mag_off[1] = 0.5f * (cmp_mag_min[1] + cmp_mag_max[1]);
				if ((cmp_mag_max[2] - cmp_mag_min[2]) >= 25.0f) {
					cmp_mag_off[2] = 0.5f * (cmp_mag_min[2] + cmp_mag_max[2]);
				}
				cmp_cal_ready = true;
			}
		}

		mx = raw_m[0] - cmp_mag_off[0];
		my = raw_m[1] - cmp_mag_off[1];
		mz = raw_m[2] - cmp_mag_off[2];
		field_ut = sqrtf(mx * mx + my * my + mz * mz);

		/* 3D Tilt Compensation using BMI270 gravity vector */
		float hx = mx;
		float hy = my;
		float anorm = sqrtf(ax * ax + ay * ay + az * az);

		if (anorm > 3.0f && anorm < 18.0f) {
			float ux = ax / anorm;
			float uy = ay / anorm;
			float uz = az / anorm;

			if (uz > -0.80f) {
				float inv_1puz = 1.0f / (1.0f + uz);

				hx = (1.0f - ux * ux * inv_1puz) * mx -
				     (ux * uy * inv_1puz) * my -
				     ux * mz;
				hy = -(ux * uy * inv_1puz) * mx +
				     (1.0f - uy * uy * inv_1puz) * my -
				     uy * mz;
			}
		}

		float hnorm = sqrtf(hx * hx + hy * hy);

		if (hnorm > 1.0f) {
			float nx = hx / hnorm;
			float ny = hy / hnorm;

			if (!cmp_dir_seeded) {
				cmp_dir_x = nx;
				cmp_dir_y = ny;
				cmp_dir_seeded = true;
			} else {
				cmp_dir_x = 0.65f * cmp_dir_x + 0.35f * nx;
				cmp_dir_y = 0.65f * cmp_dir_y + 0.35f * ny;
				float dn = sqrtf(cmp_dir_x * cmp_dir_x + cmp_dir_y * cmp_dir_y);

				if (dn > 1e-4f) {
					cmp_dir_x /= dn;
					cmp_dir_y /= dn;
				}
			}
		}
	}

	/* Heading in degrees (0 = North at 12 o'clock, 90 = East, 180 = South, 270 = West) */
	float hdg_rad = atan2f(-cmp_dir_x, cmp_dir_y);
	int hdg_deg = (int)lroundf(hdg_rad * 57.2957795f);

	while (hdg_deg < 0) {
		hdg_deg += 360;
	}
	hdg_deg %= 360;

	char badge_buf[16];

	snprintf(badge_buf, sizeof(badge_buf), "%03d %s",
		 hdg_deg, cardinal_from_deg(hdg_deg));
	draw_header("COMPASS", badge_buf,
		    cmp_cal_ready ? LPM_GREEN : LPM_YELLOW, LPM_BLACK);
	draw_left_scrollbar();

	/* Compass Dial Geometry (`cx = 91, cy = 96, R_outer = 64`) */
	const int16_t cx = 91;
	const int16_t cy = 96;
	const int16_t r_outer = 64;

	/* Outer double bezel ring */
	draw_circle_ring(cx, cy, r_outer, r_outer - 2, LPM_BLACK);
	draw_circle_ring(cx, cy, r_outer - 6, r_outer - 6, LPM_BLACK);

	/* Fixed 12-o'clock top lubber triangle marker just above outer ring */
	lpm_fb_fill_quad(cx, cy - r_outer - 1,
			 cx - 4, cy - r_outer - 6,
			 cx + 4, cy - r_outer - 6,
			 cx + 4, cy - r_outer - 6,
			 LPM_RED);

	/* 24 degree ticks around the perimeter (every 15 deg) */
	for (int deg = 0; deg < 360; deg += 15) {
		float ang = (float)deg * 0.0174532925f;
		float sa = sinf(ang);
		float ca = cosf(ang);
		int16_t r1 = r_outer - 2;
		int16_t r0 = ((deg % 90) == 0) ? (r_outer - 8) :
			     ((deg % 45) == 0) ? (r_outer - 6) :
						 (r_outer - 5);
		int16_t x0 = (int16_t)lroundf((float)cx + (float)r0 * sa);
		int16_t y0 = (int16_t)lroundf((float)cy - (float)r0 * ca);
		int16_t x1 = (int16_t)lroundf((float)cx + (float)r1 * sa);
		int16_t y1 = (int16_t)lroundf((float)cy - (float)r1 * ca);

		if ((deg % 90) == 0) {
			lpm_fb_draw_line_thick(x0, y0, x1, y1, LPM_BLACK);
		} else {
			lpm_fb_set_pixel((uint16_t)x0, (uint16_t)y0, LPM_BLACK);
			lpm_fb_set_pixel((uint16_t)x1, (uint16_t)y1, LPM_BLACK);
		}
	}

	/*
	 * Rotating Compass Rose Cardinal Labels (N, E, S, W) at R = 48
	 * North vector in screen coordinates is (+cmp_dir_x, -cmp_dir_y)
	 * East  vector in screen coordinates is (+cmp_dir_y, +cmp_dir_x)
	 */
	const float r_card = 47.0f;
	static const struct {
		const char *lbl;
		float nf;
		float ef;
		uint8_t fg;
	} card_pts[4] = {
		{ "N",  1.0f,  0.0f, LPM_RED   },
		{ "E",  0.0f,  1.0f, LPM_BLACK },
		{ "S", -1.0f,  0.0f, LPM_BLACK },
		{ "W",  0.0f, -1.0f, LPM_BLACK },
	};

	for (int i = 0; i < 4; i++) {
		float vx = card_pts[i].nf * cmp_dir_x + card_pts[i].ef * cmp_dir_y;
		float vy = card_pts[i].nf * cmp_dir_y - card_pts[i].ef * cmp_dir_x;
		int16_t lx = (int16_t)lroundf((float)cx + r_card * vx) - 2;
		int16_t ly = (int16_t)lroundf((float)cy - r_card * vy) - 3;

		ui_draw_text((uint16_t)lx, (uint16_t)ly,
			     card_pts[i].lbl, card_pts[i].fg, LPM_WHITE, 1U);
	}

	/*
	 * Two-Half Diamond Compass Needle pointing to Magnetic North:
	 *   North Tip  = (cx + R_tip * cmp_dir_x,  cy - R_tip * cmp_dir_y)  [LPM_RED]
	 *   South Tail = (cx - R_tail * cmp_dir_x, cy + R_tail * cmp_dir_y) [LPM_CYAN]
	 *   Side Wings = (cx +/- R_wing * cmp_dir_y, cy +/- R_wing * cmp_dir_x)
	 */
	const float r_tip  = 39.0f;
	const float r_tail = 35.0f;
	const float r_wing = 7.5f;

	int16_t nx = (int16_t)lroundf((float)cx + r_tip * cmp_dir_x);
	int16_t ny = (int16_t)lroundf((float)cy - r_tip * cmp_dir_y);
	int16_t sx = (int16_t)lroundf((float)cx - r_tail * cmp_dir_x);
	int16_t sy = (int16_t)lroundf((float)cy + r_tail * cmp_dir_y);
	int16_t wx1 = (int16_t)lroundf((float)cx - r_wing * cmp_dir_y);
	int16_t wy1 = (int16_t)lroundf((float)cy - r_wing * cmp_dir_x);
	int16_t wx2 = (int16_t)lroundf((float)cx + r_wing * cmp_dir_y);
	int16_t wy2 = (int16_t)lroundf((float)cy + r_wing * cmp_dir_x);

	/* South needle half (Cyan with Black border) */
	lpm_fb_fill_quad(sx, sy, wx1, wy1, cx, cy, wx2, wy2, LPM_CYAN);
	lpm_fb_draw_line_thick(sx, sy, wx1, wy1, LPM_BLACK);
	lpm_fb_draw_line_thick(sx, sy, wx2, wy2, LPM_BLACK);

	/* North needle half (Red with Black border) */
	lpm_fb_fill_quad(nx, ny, wx1, wy1, cx, cy, wx2, wy2, LPM_RED);
	lpm_fb_draw_line_thick(nx, ny, wx1, wy1, LPM_BLACK);
	lpm_fb_draw_line_thick(nx, ny, wx2, wy2, LPM_BLACK);
	lpm_fb_draw_line_thick(wx1, wy1, wx2, wy2, LPM_BLACK);

	/* Center pivot hub (Yellow brass cap with Black ring & center pin) */
	fill_circle_disc(cx, cy, 5, LPM_BLACK);
	fill_circle_disc(cx, cy, 3, LPM_YELLOW);
	fill_circle_disc(cx, cy, 1, LPM_BLACK);

	/* Corner Telemetry Readouts outside the R=64 dial */
	char ut_buf[16];
	char xy_l[16];
	char xy_r[16];

	snprintf(ut_buf, sizeof(ut_buf), "%uUT",
		 valid ? (unsigned int)lroundf(field_ut) : 0U);
	ui_draw_text(10U, 22U, ut_buf, LPM_BLACK, LPM_WHITE, 1U);
	ui_draw_text(146U, 22U, !valid ? "ERR" : (cmp_cal_ready ? "CAL" : "ROT"),
		     !valid ? LPM_RED : (cmp_cal_ready ? LPM_GREEN : LPM_YELLOW),
		     LPM_WHITE, 1U);

	snprintf(xy_l, sizeof(xy_l), "X:%+d", valid ? (int)lroundf(mx) : 0);
	snprintf(xy_r, sizeof(xy_r), "Y:%+d", valid ? (int)lroundf(my) : 0);
	ui_draw_text(10U, 162U, xy_l, LPM_BLACK, LPM_WHITE, 1U);
	uint16_t yr_w = ui_text_width(xy_r, 1U);

	ui_draw_text((uint16_t)(166U - yr_w), 162U, xy_r, LPM_BLACK, LPM_WHITE, 1U);
}

static void sync_mode_side_effects(void)
{
	ble_mgr_set_debug_fast_poll(cur_mode == (uint8_t)SDBG_MODE_BLE);
	feedback_mgr_set_led_continuous(cur_mode == (uint8_t)SDBG_MODE_LED);
	sensor_mgr_set_compass_fast_poll(cur_mode == (uint8_t)SDBG_MODE_COMPASS);
	if (cur_mode != (uint8_t)SDBG_MODE_LED) {
		led_focus = (uint8_t)LED_FOCUS_PAGE;
	}
	if (cur_mode != (uint8_t)SDBG_MODE_BUZZER) {
		feedback_mgr_stop_buzzer_debug();
	}
}

static void sensors_on_enter(void)
{
	sensor_mgr_poll_bmi_now();
	power_mgr_request_immediate_publish();
	sync_mode_side_effects();
}

static void sensors_on_exit(void)
{
	ble_mgr_set_debug_fast_poll(false);
	feedback_mgr_set_led_continuous(false);
	feedback_mgr_stop_buzzer_debug();
	sensor_mgr_set_compass_fast_poll(false);
	led_focus = (uint8_t)LED_FOCUS_PAGE;
}

static void sensors_on_render(enum watch_power_state pwr_state)
{
	ARG_UNUSED(pwr_state);

	gfx_clear(LPM_WHITE);

	if (cur_mode == (uint8_t)SDBG_MODE_BMI_LOG) {
		render_bmi_log();
	} else if (cur_mode == (uint8_t)SDBG_MODE_ENV_GRAPHS) {
		render_env_graphs();
	} else if (cur_mode == (uint8_t)SDBG_MODE_POWER) {
		render_power_debug();
	} else if (cur_mode == (uint8_t)SDBG_MODE_BLE) {
		render_ble_debug();
	} else if (cur_mode == (uint8_t)SDBG_MODE_LED) {
		render_led_debug();
	} else if (cur_mode == (uint8_t)SDBG_MODE_BUZZER) {
		render_buzzer_debug();
	} else if (cur_mode == (uint8_t)SDBG_MODE_COMPASS) {
		render_compass_debug();
	} else {
		render_system_info();
	}
}

static bool sensors_on_input(const struct watch_input_msg *in)
{
	if (in == NULL) {
		return false;
	}

	/* In LED / RGB mode, when COLOUR or BRIGHTNESS is focused, SW_2/SW_3 step it */
	if (cur_mode == (uint8_t)SDBG_MODE_LED &&
	    led_focus != (uint8_t)LED_FOCUS_PAGE &&
	    (in->type == WATCH_INPUT_SHORT_PRESS ||
	     in->type == WATCH_INPUT_LONG_PRESS ||
	     in->type == WATCH_INPUT_REPEAT)) {
		if (in->button == WATCH_BTN_SW2_TOP_LEFT) {
			if (led_focus == (uint8_t)LED_FOCUS_COLOUR) {
				feedback_mgr_step_led_color(+1);
			} else {
				feedback_mgr_step_led_brightness(+1);
			}
			if (in->type == WATCH_INPUT_SHORT_PRESS) {
				feedback_mgr_click();
			}
			return true;
		}
		if (in->button == WATCH_BTN_SW3_BOTTOM_LEFT) {
			if (led_focus == (uint8_t)LED_FOCUS_COLOUR) {
				feedback_mgr_step_led_color(-1);
			} else {
				feedback_mgr_step_led_brightness(-1);
			}
			if (in->type == WATCH_INPUT_SHORT_PRESS) {
				feedback_mgr_click();
			}
			return true;
		}
	}

	/* In BUZZER TUNER mode, while buzzer is ON, SW_2/SW_3 step frequency +/-25 Hz */
	if (cur_mode == (uint8_t)SDBG_MODE_BUZZER) {
		struct watch_buzzer_debug_state bst;

		feedback_mgr_get_buzzer_debug_state(&bst);
		if (bst.active &&
		    (in->type == WATCH_INPUT_SHORT_PRESS ||
		     in->type == WATCH_INPUT_LONG_PRESS ||
		     in->type == WATCH_INPUT_REPEAT)) {
			if (in->button == WATCH_BTN_SW2_TOP_LEFT) {
				feedback_mgr_step_buzzer_freq(+1);
				return true;
			}
			if (in->button == WATCH_BTN_SW3_BOTTOM_LEFT) {
				feedback_mgr_step_buzzer_freq(-1);
				return true;
			}
		}
	}

	/* Left buttons scroll debug modes (wrap-around); Bottom-Right falls through to app_mgr */
	if (in->type == WATCH_INPUT_SHORT_PRESS) {
		if (in->button == WATCH_BTN_SW2_TOP_LEFT) {
			cur_mode = (cur_mode == 0U)
					   ? (uint8_t)(SDBG_MODE_COUNT - 1U)
					   : (uint8_t)(cur_mode - 1U);
			sync_mode_side_effects();
			feedback_mgr_click();
			return true;
		}
		if (in->button == WATCH_BTN_SW3_BOTTOM_LEFT) {
			cur_mode = (uint8_t)((cur_mode + 1U) % (uint8_t)SDBG_MODE_COUNT);
			sync_mode_side_effects();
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
				pwr_span_idx = (uint8_t)((pwr_span_idx + 1U) %
							 ARRAY_SIZE(env_spans));
				power_mgr_request_immediate_publish();
				feedback_mgr_click();
				return true;
			}
			if (cur_mode == (uint8_t)SDBG_MODE_BLE) {
				ble_span_idx = (uint8_t)((ble_span_idx + 1U) %
							 ARRAY_SIZE(ble_spans));
				feedback_mgr_click();
				return true;
			}
			if (cur_mode == (uint8_t)SDBG_MODE_LED) {
				led_focus = (uint8_t)((led_focus + 1U) %
						      (uint8_t)LED_FOCUS_COUNT);
				feedback_mgr_click();
				return true;
			}
			if (cur_mode == (uint8_t)SDBG_MODE_BUZZER) {
				feedback_mgr_toggle_buzzer_debug();
				return true;
			}
			if (cur_mode == (uint8_t)SDBG_MODE_COMPASS) {
				reset_compass_cal();
				feedback_mgr_click();
				return true;
			}
			if (cur_mode == (uint8_t)SDBG_MODE_SYSTEM) {
				flash_log_refresh_stats();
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
	switch (evt->kind) {
	case WATCH_EVT_TIME:
		return (cur_mode == (uint8_t)SDBG_MODE_SYSTEM);
	case WATCH_EVT_BLE:
		return (cur_mode == (uint8_t)SDBG_MODE_BLE);
	case WATCH_EVT_POWER:
		return (cur_mode == (uint8_t)SDBG_MODE_POWER);
	case WATCH_EVT_SENSOR:
		return (cur_mode == (uint8_t)SDBG_MODE_BMI_LOG ||
			cur_mode == (uint8_t)SDBG_MODE_ENV_GRAPHS ||
			cur_mode == (uint8_t)SDBG_MODE_POWER ||
			cur_mode == (uint8_t)SDBG_MODE_COMPASS ||
			cur_mode == (uint8_t)SDBG_MODE_SYSTEM);
	default:
		return false;
	}
}

WATCH_APP_DEFINE(app_03_sensors,
	.name                  = "Sensors",
	.sensor_leases         = WATCH_LEASE_ENV_SLOW,
	.active_tick_ms        = 0U,
	.inactivity_timeout_ms = 120000U,
	.on_enter              = sensors_on_enter,
	.on_exit               = sensors_on_exit,
	.on_render             = sensors_on_render,
	.on_input              = sensors_on_input,
	.on_event              = sensors_on_event,
);
