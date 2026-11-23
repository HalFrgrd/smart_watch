/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Real-Time 30 FPS 9-Axis Colored 3D Cube (`BMI270` + `BMM150`)
 *
 * Acquires `WATCH_LEASE_IMU_60HZ | WATCH_LEASE_MAG_30HZ` on entry and releases
 * both sensors back into ultra-low-power sleep automatically on exit.
 */

#include "app_mgr/watch_app.h"
#include "managers/feedback_mgr.h"
#include "managers/sensor_mgr.h"
#include "ui/fonts.h"
#include "ui/gfx.h"

#include <math.h>
#include <stdio.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/util.h>

static const float cube_verts[8][3] = {
	{ -27.0f, -27.0f, -27.0f },
	{  27.0f, -27.0f, -27.0f },
	{  27.0f,  27.0f, -27.0f },
	{ -27.0f,  27.0f, -27.0f },
	{ -27.0f, -27.0f,  27.0f },
	{  27.0f, -27.0f,  27.0f },
	{  27.0f,  27.0f,  27.0f },
	{ -27.0f,  27.0f,  27.0f },
};

static const struct {
	uint8_t idx[4];
	uint8_t color;
} cube_faces[6] = {
	{ { 4, 5, 6, 7 }, LPM_RED     }, /* +Z (Top)   */
	{ { 1, 0, 3, 2 }, LPM_CYAN    }, /* -Z (Bot)   */
	{ { 7, 6, 2, 3 }, LPM_GREEN   }, /* +Y (North) */
	{ { 0, 1, 5, 4 }, LPM_MAGENTA }, /* -Y (South) */
	{ { 5, 1, 2, 6 }, LPM_BLUE    }, /* +X (East)  */
	{ { 0, 4, 7, 3 }, LPM_YELLOW  }, /* -X (West)  */
};

/* Persistent AHRS + hard-iron calibration state across visits */
static float qw = 1.0f, qx = 0.0f, qy = 0.0f, qz = 0.0f;
static float int_ex, int_ey, int_ez;
static float yaw_zero_rad;
static bool quat_seeded;
static bool request_yaw_zero;
static bool use_mag = true;
static uint32_t prev_imu_cyc;
static int64_t last_text_ms;
static int64_t fps_win_start_ms;
static uint32_t fps_win_frames;

static float mag_min[3] = {  1e6f,  1e6f,  1e6f };
static float mag_max[3] = { -1e6f, -1e6f, -1e6f };
static float mag_off[3] = {  0.0f,  0.0f,  0.0f };
static bool mag_cal_ready;

static char text_acc[32] = "A:+0.0 +0.0 +9.8";
static char text_mag[32] = "M:  +0   +0   +0";
static char text_fps[16] = "-- FPS";

static void seed_quat_from_gravity(float ax, float ay, float az)
{
	float n = sqrtf(ax * ax + ay * ay + az * az);

	if (n < 1.0f) {
		qw = 1.0f;
		qx = 0.0f;
		qy = 0.0f;
		qz = 0.0f;
		return;
	}
	ax /= n;
	ay /= n;
	az /= n;

	if (az >= 0.0f) {
		float s = sqrtf(2.0f * (1.0f + az));

		qw = 0.5f * s;
		qx = ay / s;
		qy = -ax / s;
		qz = 0.0f;
	} else {
		float s = sqrtf(2.0f * (1.0f - az));

		qw = ay / s;
		qx = 0.5f * s;
		qy = 0.0f;
		qz = ax / s;
	}
}

static void format_acc_axis(char *dst, size_t cap, float v)
{
	if (!isfinite(v)) {
		v = 0.0f;
	}
	int tenths = (int)roundf(fabsf(v) * 10.0f);
	char sign = (v < -0.04f) ? '-' : '+';

	if (tenths < 0) {
		tenths = 0;
	}
	if (tenths >= 100) {
		int whole = CLAMP((tenths + 5) / 10, 0, 99);

		snprintf(dst, cap, "%c%2d ", sign, whole);
	} else {
		snprintf(dst, cap, "%c%u.%u", sign,
			 (unsigned int)(tenths / 10) % 10U,
			 (unsigned int)(tenths % 10));
	}
}

static void format_mag_axis(char *dst, size_t cap, float v)
{
	int iv = (int)roundf(v);

	iv = CLAMP(iv, -999, 999);
	if (iv >= 0) {
		if (iv >= 100) {
			snprintf(dst, cap, "+%3d", iv);
		} else if (iv >= 10) {
			snprintf(dst, cap, " +%2d", iv);
		} else {
			snprintf(dst, cap, "  +%d", iv);
		}
	} else {
		int av = -iv;

		if (av >= 100) {
			snprintf(dst, cap, "-%3d", av);
		} else if (av >= 10) {
			snprintf(dst, cap, " -%2d", av);
		} else {
			snprintf(dst, cap, "  -%d", av);
		}
	}
}

static void cube_on_enter(void)
{
	quat_seeded = false;
	int_ex = 0.0f;
	int_ey = 0.0f;
	int_ez = 0.0f;
	prev_imu_cyc = k_cycle_get_32();
	last_text_ms = 0;
	fps_win_start_ms = k_uptime_get();
	fps_win_frames = 0U;
	snprintf(text_fps, sizeof(text_fps), "-- FPS");
}

static bool cube_on_input(const struct watch_input_msg *input)
{
	if (input->type == WATCH_INPUT_SHORT_PRESS) {
		if (input->button == WATCH_BTN_SW1_TOP_RIGHT) {
			use_mag = !use_mag;
			/* Clear gyro-bias integrators so any mag-induced wind-up doesn't spin 6-DOF */
			int_ex = 0.0f;
			int_ey = 0.0f;
			int_ez = 0.0f;
			feedback_mgr_click();
			return true;
		}
		if (input->button == WATCH_BTN_SW3_BOTTOM_LEFT) {
			request_yaw_zero = true;
			feedback_mgr_click();
			return true;
		}
	}
	return false;
}

static void cube_on_render(enum watch_power_state pwr_state)
{
	ARG_UNUSED(pwr_state);

	struct imu_9dof_sample s;
	float ax = 0.0f, ay = 0.0f, az = 9.81f;
	float gx = 0.0f, gy = 0.0f, gz = 0.0f;
	float mx = 0.0f, my = 0.0f, mz = 0.0f;
	bool has_mag = false;

	if (sensor_mgr_read_9dof_fast(&s) == 0) {
		ax = s.ax_ms2;
		ay = s.ay_ms2;
		az = s.az_ms2;
		gx = s.gx_rads;
		gy = s.gy_rads;
		gz = s.gz_rads;
		has_mag = s.mag_valid;

		if (has_mag) {
			float m_scr[3] = { s.mx_ut, s.my_ut, s.mz_ut };
			float m_mag = sqrtf(m_scr[0] * m_scr[0] +
					    m_scr[1] * m_scr[1] +
					    m_scr[2] * m_scr[2]);

			if (m_mag > 5.0f && m_mag < 1200.0f) {
				int axes_ready = 0;

				for (int k = 0; k < 3; k++) {
					if (m_scr[k] < mag_min[k]) {
						mag_min[k] = m_scr[k];
					}
					if (m_scr[k] > mag_max[k]) {
						mag_max[k] = m_scr[k];
					}
					if ((mag_max[k] - mag_min[k]) >= 25.0f) {
						mag_off[k] = 0.5f * (mag_min[k] + mag_max[k]);
						axes_ready++;
					}
				}
				if (axes_ready >= 2) {
					mag_cal_ready = true;
				}
			}

			mx = m_scr[0] - mag_off[0];
			my = m_scr[1] - mag_off[1];
			mz = m_scr[2] - mag_off[2];
		}
	}

	uint32_t now_cyc = k_cycle_get_32();
	float dt = (float)k_cyc_to_us_floor32(now_cyc - prev_imu_cyc) * 1.0e-6f;

	prev_imu_cyc = now_cyc;
	if (dt <= 0.0f || dt > 0.2f) {
		dt = 0.0333f;
	}

	if (!quat_seeded) {
		seed_quat_from_gravity(ax, ay, az);
		quat_seeded = true;
	} else {
		float ex = 0.0f, ey = 0.0f, ez = 0.0f;
		float anorm = sqrtf(ax * ax + ay * ay + az * az);

		if (anorm > 4.9f && anorm < 15.7f) {
			float axn = ax / anorm;
			float ayn = ay / anorm;
			float azn = az / anorm;

			float vx = 2.0f * (qx * qz - qw * qy);
			float vy = 2.0f * (qy * qz + qw * qx);
			float vz = qw * qw - qx * qx - qy * qy + qz * qz;

			ex += (ayn * vz - azn * vy) * 2.5f;
			ey += (azn * vx - axn * vz) * 2.5f;
			ez += (axn * vy - ayn * vx) * 2.5f;
		}

		if (use_mag && has_mag && mag_cal_ready) {
			float mnorm = sqrtf(mx * mx + my * my + mz * mz);

			if (mnorm > 8.0f && mnorm < 120.0f) {
				float mxn = mx / mnorm;
				float myn = my / mnorm;
				float mzn = mz / mnorm;

				float r00 = 1.0f - 2.0f * (qy * qy + qz * qz);
				float r01 = 2.0f * (qx * qy - qw * qz);
				float r02 = 2.0f * (qx * qz + qw * qy);
				float r10 = 2.0f * (qx * qy + qw * qz);
				float r11 = 1.0f - 2.0f * (qx * qx + qz * qz);
				float r12 = 2.0f * (qy * qz - qw * qx);
				float r20 = 2.0f * (qx * qz - qw * qy);
				float r21 = 2.0f * (qy * qz + qw * qx);
				float r22 = 1.0f - 2.0f * (qx * qx + qy * qy);

				float hx = r00 * mxn + r01 * myn + r02 * mzn;
				float hy = r10 * mxn + r11 * myn + r12 * mzn;
				float hz = r20 * mxn + r21 * myn + r22 * mzn;

				float by = sqrtf(hx * hx + hy * hy);
				float bz = hz;

				float wx = r10 * by + r20 * bz;
				float wy = r11 * by + r21 * bz;
				float wz = r12 * by + r22 * bz;

				ex += (myn * wz - mzn * wy) * 1.2f;
				ey += (mzn * wx - mxn * wz) * 1.2f;
				ez += (mxn * wy - myn * wx) * 1.2f;
			}
		}

		const float ki = 0.05f;

		int_ex = CLAMP(int_ex + ki * ex * dt, -0.25f, 0.25f);
		int_ey = CLAMP(int_ey + ki * ey * dt, -0.25f, 0.25f);
		int_ez = CLAMP(int_ez + ki * ez * dt, -0.25f, 0.25f);

		float wx_tot = gx + ex + int_ex;
		float wy_tot = gy + ey + int_ey;
		float wz_tot = gz + ez + int_ez;

		float half_dt = 0.5f * dt;
		float nqw = qw + (-qx * wx_tot - qy * wy_tot - qz * wz_tot) * half_dt;
		float nqx = qx + ( qw * wx_tot + qy * wz_tot - qz * wy_tot) * half_dt;
		float nqy = qy + ( qw * wy_tot - qx * wz_tot + qz * wx_tot) * half_dt;
		float nqz = qz + ( qw * wz_tot + qx * wy_tot - qy * wx_tot) * half_dt;

		float qn = sqrtf(nqw * nqw + nqx * nqx + nqy * nqy + nqz * nqz);

		if (qn > 1.0e-6f) {
			qw = nqw / qn;
			qx = nqx / qn;
			qy = nqy / qn;
			qz = nqz / qn;
		}
	}

	if (request_yaw_zero) {
		float y_wx = 2.0f * (qx * qy - qw * qz);
		float y_wy = 1.0f - 2.0f * (qx * qx + qz * qz);

		yaw_zero_rad = atan2f(-y_wx, y_wy);
		request_yaw_zero = false;
	}

	float half_yz = -0.5f * yaw_zero_rad;
	float cz = cosf(half_yz);
	float sz = sinf(half_yz);
	float eqw = cz * qw - sz * qz;
	float eqx = cz * qx - sz * qy;
	float eqy = cz * qy + sz * qx;
	float eqz = cz * qz + sz * qw;

	float rt00 = 1.0f - 2.0f * (eqy * eqy + eqz * eqz);
	float rt01 = 2.0f * (eqx * eqy + eqw * eqz);
	float rt02 = 2.0f * (eqx * eqz - eqw * eqy);
	float rt10 = 2.0f * (eqx * eqy - eqw * eqz);
	float rt11 = 1.0f - 2.0f * (eqx * eqx + eqz * eqz);
	float rt12 = 2.0f * (eqy * eqz + eqw * eqx);
	float rt20 = 2.0f * (eqx * eqz + eqw * eqy);
	float rt21 = 2.0f * (eqy * eqz - eqw * eqx);
	float rt22 = 1.0f - 2.0f * (eqx * eqx + eqy * eqy);

	int16_t proj_x[8], proj_y[8];
	float rot_z[8];

	for (int i = 0; i < 8; i++) {
		float vx = cube_verts[i][0];
		float vy = cube_verts[i][1];
		float vz = cube_verts[i][2];

		float sx3 = rt00 * vx + rt01 * vy + rt02 * vz;
		float sy3 = rt10 * vx + rt11 * vy + rt12 * vz;
		float sz3 = rt20 * vx + rt21 * vy + rt22 * vz;

		float z_cam = 130.0f - sz3;

		if (z_cam < 40.0f) {
			z_cam = 40.0f;
		}
		float scale = 138.0f / z_cam;

		proj_x[i] = (int16_t)roundf(88.0f + sx3 * scale);
		proj_y[i] = (int16_t)roundf(61.0f - sy3 * scale);
		rot_z[i] = sz3;
	}

	gfx_clear(LPM_WHITE);

	int vis_idx[6];
	float vis_z[6];
	int num_vis = 0;

	for (int f = 0; f < 6; f++) {
		uint8_t a = cube_faces[f].idx[0];
		uint8_t b = cube_faces[f].idx[1];
		uint8_t c = cube_faces[f].idx[2];
		uint8_t d = cube_faces[f].idx[3];

		int32_t cross2d = (int32_t)(proj_x[b] - proj_x[a]) *
				  (int32_t)(proj_y[c] - proj_y[a]) -
				  (int32_t)(proj_y[b] - proj_y[a]) *
				  (int32_t)(proj_x[c] - proj_x[a]);

		if (cross2d < 0) {
			vis_idx[num_vis] = f;
			vis_z[num_vis] = rot_z[a] + rot_z[b] + rot_z[c] + rot_z[d];
			num_vis++;
		}
	}

	for (int i = 0; i < num_vis - 1; i++) {
		for (int j = i + 1; j < num_vis; j++) {
			if (vis_z[j] < vis_z[i]) {
				float tz = vis_z[i];
				int ti = vis_idx[i];

				vis_z[i] = vis_z[j];
				vis_idx[i] = vis_idx[j];
				vis_z[j] = tz;
				vis_idx[j] = ti;
			}
		}
	}

	for (int k = 0; k < num_vis; k++) {
		int f = vis_idx[k];
		uint8_t a = cube_faces[f].idx[0];
		uint8_t b = cube_faces[f].idx[1];
		uint8_t c = cube_faces[f].idx[2];
		uint8_t d = cube_faces[f].idx[3];

		lpm_fb_fill_quad(proj_x[a], proj_y[a],
				 proj_x[b], proj_y[b],
				 proj_x[c], proj_y[c],
				 proj_x[d], proj_y[d],
				 cube_faces[f].color);

		lpm_fb_draw_line_thick(proj_x[a], proj_y[a], proj_x[b], proj_y[b], LPM_BLACK);
		lpm_fb_draw_line_thick(proj_x[b], proj_y[b], proj_x[c], proj_y[c], LPM_BLACK);
		lpm_fb_draw_line_thick(proj_x[c], proj_y[c], proj_x[d], proj_y[d], LPM_BLACK);
		lpm_fb_draw_line_thick(proj_x[d], proj_y[d], proj_x[a], proj_y[a], LPM_BLACK);
	}

	gfx_fill_rect(6U, 123U, 164U, 1U, LPM_BLACK);

	int64_t now_ms = k_uptime_get();

	fps_win_frames++;
	int64_t fps_elapsed_ms = now_ms - fps_win_start_ms;

	if (fps_elapsed_ms >= 500) {
		int fps_val = CLAMP((int)(((fps_win_frames * 1000U) + (uint32_t)(fps_elapsed_ms / 2)) /
					  (uint32_t)fps_elapsed_ms),
				    0, 99);

		snprintf(text_fps, sizeof(text_fps), "%2d FPS", fps_val);
		fps_win_start_ms = now_ms;
		fps_win_frames = 0U;
	}

	/* Top-left AHRS mode badge (`9DOF` = BMI270+BMM150, `6DOF` = BMI270-only) */
	const char *mode_label = use_mag ? "9DOF" : "6DOF";
	uint8_t mode_fill = use_mag ? (mag_cal_ready ? LPM_GREEN : LPM_YELLOW) : LPM_CYAN;

	gfx_fill_chamfer_box(10U, 3U, 31U, 15U, mode_fill, LPM_BLACK);
	ui_draw_text(14U, 7U, mode_label, LPM_BLACK, mode_fill, 1U);

	/* Top-right FPS readout */
	ui_draw_text(136U, 4U, text_fps, LPM_BLACK, LPM_WHITE, 1U);

	if ((now_ms - last_text_ms) >= 100) {
		char ax_b[8], ay_b[8], az_b[8];
		char mx_b[8], my_b[8], mz_b[8];

		format_acc_axis(ax_b, sizeof(ax_b), ax);
		format_acc_axis(ay_b, sizeof(ay_b), ay);
		format_acc_axis(az_b, sizeof(az_b), az);
		snprintf(text_acc, sizeof(text_acc), "A:%s %s %s", ax_b, ay_b, az_b);

		format_mag_axis(mx_b, sizeof(mx_b), mx);
		format_mag_axis(my_b, sizeof(my_b), my);
		format_mag_axis(mz_b, sizeof(mz_b), mz);
		snprintf(text_mag, sizeof(text_mag), "M:%s %s %s", mx_b, my_b, mz_b);

		last_text_ms = now_ms;
	}

	ui_draw_text_compact2x(14U, 129U, text_acc, LPM_BLACK, LPM_WHITE);
	ui_draw_text_compact2x(14U, 150U, text_mag, LPM_BLACK, LPM_WHITE);
}

WATCH_APP_DEFINE(app_01_cube_3d,
	.name = "3D Cube",
	.active_tick_ms = 33U, /* 30.0 FPS hardware-paced dirty-line EasyDMA */
	.inactivity_timeout_ms = 60000U,
	.sensor_leases = WATCH_LEASE_IMU_60HZ | WATCH_LEASE_MAG_30HZ,
	.on_enter = cube_on_enter,
	.on_exit = NULL,
	.on_event = NULL,
	.on_input = cube_on_input,
	.on_render = cube_on_render,
);
