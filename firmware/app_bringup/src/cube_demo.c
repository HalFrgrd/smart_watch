/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Real-Time 9-Axis 3D Colored Cube Mode (SmartWatch rev13)
 *
 * - Sensors:
 *     U5 Bosch BMI270 6-axis IMU (0x68, 200 Hz Accel +/-4g & Gyro +/-2000 dps)
 *     U9 Bosch BMM150 3-axis Magnetometer (0x12 on BMI270 Aux I2C, 30 Hz Continuous
 *        Normal Mode + Bosch factory trim compensation -> true microteslas uT)
 *   Read together via a single zero-sleep 20-byte I2C burst (0x04..0x17) per frame
 *   (~0.63 ms @ 400 kHz) plus 2-byte non-blocking Aux re-trigger {0x4D, 0x42}.
 *
 * - Coordinate Frame (datasheet- & copper-verified rev13 F.Cu + B.Cu 90 deg CW LCD):
 *     Screen frame (looking at LCD with LED1 at 12 o'clock, LED2 at 6 o'clock):
 *       +X_scr = Right (3 o'clock = KiCad West)
 *       +Y_scr = Up    (12 o'clock = KiCad North)
 *       +Z_scr = Out of LCD glass toward viewer (= Out of B.Cu / Into F.Cu)
 *     BMI270 LGA-14 (U5 on F.Cu, Pin 1 at NE -> +X=East, +Y=North, +Z=Out_FCu):
 *       acc_scr / gyr_scr = (-X_bmi, +Y_bmi, -Z_bmi)   [det = +1]
 *     BMM150 WLCSP-12 flip-chip (U9 on F.Cu, A1 at NE -> +X=East, +Y=South, +Z=Out_BCu):
 *       mag_scr           = (-X_bmm, -Y_bmm, +Z_bmm)   [det = +1]
 *
 * - Fusion & Rendering:
 *     9-axis Mahony quaternion AHRS + live min/max hard-iron auto-calibration
 *     (automatically cancels U7 magnetic buzzer DC offset once rotated >= 25 uT).
 *     Perspective-projected 6-color solid cube + 2px black edges on Paper-White
 *     background, bold 2x Accelerometer (m/s^2) and Magnetometer (uT) readout
 *     below the cube, JDI Section 6.2 dirty-line EasyDMA flush capped at 60.0 FPS.
 */

#include "cube_demo.h"
#include "lpm013m126a.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <SEGGER_RTT.h>

#include <zephyr/kernel.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/util.h>

#define BMI270_I2C_ADDR         0x68U
#define BMM150_I2C_ADDR         0x12U
#define BMM150_CHIP_ID_VAL      0x32U
#define BMM150_XY_OVERFLOW_VAL  (-4096)
#define BMM150_Z_OVERFLOW_VAL   (-16384)

/* +/-4g -> 4 * 9.80665 / 32768 m/s^2/LSB; +/-2000 dps -> (2000/32768)*(pi/180) rad/s/LSB */
#define ACC_LSB_TO_MS2          0.0011971008f
#define GYR_LSB_TO_RADS         0.0010652644f

/* Minimum frame period = 16,667 us -> strict 60.0 FPS cap */
#define MIN_FRAME_PERIOD_US     16667U

/* Bosch BMM150 factory trim register block (0x5D..0x71 = 21 bytes) */
struct bmm150_trim_regs {
	int8_t x1;
	int8_t y1;
	uint16_t reserved1;
	uint8_t reserved2;
	int16_t z4;
	int8_t x2;
	int8_t y2;
	uint16_t reserved3;
	int16_t z2;
	uint16_t z1;
	uint16_t xyz1;
	int16_t z3;
	int8_t xy2;
	uint8_t xy1;
} __packed;

static int aux_write_reg(const struct device *i2c_bus, uint8_t reg, uint8_t val)
{
	int ret = i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x4FU, val);

	if (ret != 0) {
		return ret;
	}
	ret = i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x4EU, reg);
	if (ret != 0) {
		return ret;
	}
	k_msleep(3);
	return 0;
}

static int aux_read_block(const struct device *i2c_bus, uint8_t start_reg, uint8_t *dst, size_t len)
{
	size_t done = 0U;

	/* BMI270 manual burst mode 0x83 reads 8 bytes per trigger into DATA_0..DATA_7 */
	int ret = i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x4CU, 0x83U);

	if (ret != 0) {
		return ret;
	}

	while (done < len) {
		uint8_t chunk[8] = { 0 };
		size_t take = ((len - done) > 8U) ? 8U : (len - done);

		ret = i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x4DU,
					 (uint8_t)(start_reg + done));
		if (ret != 0) {
			return ret;
		}
		k_msleep(3);
		ret = i2c_burst_read(i2c_bus, BMI270_I2C_ADDR, 0x04U, chunk, 8U);
		if (ret != 0) {
			return ret;
		}
		memcpy(&dst[done], chunk, take);
		done += take;
	}

	return 0;
}

/* Bosch BMM150 Datasheet Section 4.3.2 temperature/Hall-compensated X/Y (16 LSB = 1 uT) */
static float bmm150_comp_xy_ut(const struct bmm150_trim_regs *t, int16_t xy, uint16_t rhall,
			       bool is_x)
{
	if (xy == BMM150_XY_OVERFLOW_VAL) {
		return 0.0f;
	}
	uint16_t rh = (rhall != 0U) ? rhall : t->xyz1;

	if (rh == 0U || t->xyz1 == 0U) {
		return (float)xy * 0.3f;
	}

	int8_t txy1 = is_x ? t->x1 : t->y1;
	int8_t txy2 = is_x ? t->x2 : t->y2;
	uint16_t pre = (uint16_t)((((int32_t)t->xyz1) << 14) / rh);
	int16_t val = (int16_t)(pre - (uint16_t)0x4000U);
	int32_t temp1 = ((int32_t)t->xy2) * ((((int32_t)val) * ((int32_t)val)) >> 7);
	int32_t temp2 = ((int32_t)val) * ((int32_t)(((int16_t)t->xy1) << 7));
	int32_t temp3 = (((((temp1 + temp2) >> 9) + (int32_t)0x100000) *
			  ((int32_t)(((int16_t)txy2) + (int16_t)0xA0))) >> 12);
	int16_t out = (int16_t)((((int32_t)xy) * temp3) >> 13) + (((int16_t)txy1) << 3);

	return (float)out * (1.0f / 16.0f);
}

/* Bosch BMM150 Datasheet Section 4.3.3 Hall-compensated Z (16 LSB = 1 uT) */
static float bmm150_comp_z_ut(const struct bmm150_trim_regs *t, int16_t z, uint16_t rhall)
{
	if (z == BMM150_Z_OVERFLOW_VAL) {
		return 0.0f;
	}
	uint16_t rh = (rhall != 0U) ? rhall : t->xyz1;

	if (rh == 0U || t->z2 == 0) {
		return (float)z * 0.3f;
	}

	int32_t temp1 = ((int32_t)(z - t->z4)) << 15;
	int32_t temp2 = (((int32_t)t->z3) * ((int32_t)((int16_t)rh - (int16_t)t->xyz1))) >> 2;
	int16_t temp3 = (int16_t)(((((int32_t)t->z1) * (((int16_t)rh) << 1)) + (1 << 15)) >> 16);
	int32_t denom = (int32_t)t->z2 + (int32_t)temp3;

	if (denom == 0) {
		return (float)z * 0.3f;
	}

	return (float)((temp1 - temp2) / denom) * (1.0f / 16.0f);
}

static void init_quat_from_gravity(float ax, float ay, float az,
				   float *qw, float *qx, float *qy, float *qz)
{
	float n = sqrtf(ax * ax + ay * ay + az * az);

	if (n < 1.0f) {
		*qw = 1.0f;
		*qx = 0.0f;
		*qy = 0.0f;
		*qz = 0.0f;
		return;
	}
	ax /= n;
	ay /= n;
	az /= n;

	/* Construct shortest-arc rotation q_scr_to_world such that R^T * (0,0,1) = (ax,ay,az) */
	if (az >= 0.0f) {
		float s = sqrtf(2.0f * (1.0f + az));

		*qw = 0.5f * s;
		*qx = ay / s;
		*qy = -ax / s;
		*qz = 0.0f;
	} else {
		float s = sqrtf(2.0f * (1.0f - az));

		*qw = ay / s;
		*qx = 0.5f * s;
		*qy = 0.0f;
		*qz = ax / s;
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
		int whole = (tenths + 5) / 10;

		if (whole > 99) {
			whole = 99;
		}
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

	if (iv > 999) {
		iv = 999;
	} else if (iv < -999) {
		iv = -999;
	}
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

void cube_demo_run(const struct device *i2c_bus, cube_read_btns_fn_t read_btns_fn)
{
	if (!device_is_ready(i2c_bus)) {
		printk("  [ERR] i2c20 bus not ready for 3D Cube Mode.\n");
		return;
	}

	printk("\n============================================================\n");
	printk("  3D Colored Cube Mode (BMI270 6-Axis + BMM150 3-Axis Mag)\n");
	printk("  - LCD: Paper-White background, 2.00 MHz DMA, max 60.0 FPS\n");
	printk("  - Tip: Rotate watch in a figure-8 once to auto-zero mag!\n");
	printk("  - Controls: 'c'+Enter or SW_1 = center yaw\n");
	printk("              'q'+Enter or SW_3 / SW_4 = exit to dashboard\n");
	printk("============================================================\n");

	/* Save BMI270 register state so we restore cleanly on exit */
	uint8_t orig_acc_conf = 0U, orig_acc_range = 0U;
	uint8_t orig_gyr_conf = 0U, orig_gyr_range = 0U;
	uint8_t orig_pwr_conf = 0U, orig_pwr_ctrl = 0U, orig_if_conf = 0U;

	(void)i2c_reg_read_byte(i2c_bus, BMI270_I2C_ADDR, 0x40U, &orig_acc_conf);
	(void)i2c_reg_read_byte(i2c_bus, BMI270_I2C_ADDR, 0x41U, &orig_acc_range);
	(void)i2c_reg_read_byte(i2c_bus, BMI270_I2C_ADDR, 0x42U, &orig_gyr_conf);
	(void)i2c_reg_read_byte(i2c_bus, BMI270_I2C_ADDR, 0x43U, &orig_gyr_range);
	(void)i2c_reg_read_byte(i2c_bus, BMI270_I2C_ADDR, 0x7CU, &orig_pwr_conf);
	(void)i2c_reg_read_byte(i2c_bus, BMI270_I2C_ADDR, 0x7DU, &orig_pwr_ctrl);
	(void)i2c_reg_read_byte(i2c_bus, BMI270_I2C_ADDR, 0x6BU, &orig_if_conf);

	/* Configure BMI270 for 200 Hz high-performance Accel (+/-4g) & Gyro (+/-2000 dps) + Aux */
	(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x7CU, 0x02U); /* adv_power_save = 0 */
	k_busy_wait(500U);
	(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x68U, 0x00U); /* external 4.7k Aux PU */
	(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x6BU, orig_if_conf | BIT(5));
	(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x7DU, 0x0FU); /* Aux+Gyr+Acc+Temp ON */
	(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x40U, 0xA9U); /* Accel 200 Hz perf */
	(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x41U, 0x01U); /* Accel +/-4g */
	(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x42U, 0xE9U); /* Gyro 200 Hz perf */
	(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x43U, 0x00U); /* Gyro +/-2000 dps */
	(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x4BU, (uint8_t)(BMM150_I2C_ADDR << 1));
	(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x4CU, 0x83U); /* Manual 8-byte burst */
	k_msleep(5);

	/* Wake BMM150 & configure Continuous Normal Mode @ 30 Hz + read factory trim */
	struct bmm150_trim_regs trim;
	bool bmm_ok = false;

	memset(&trim, 0, sizeof(trim));
	(void)aux_write_reg(i2c_bus, 0x4BU, 0x01U);
	k_msleep(4);

	uint8_t bmm_id = 0U;

	if (aux_read_block(i2c_bus, 0x40U, &bmm_id, 1U) == 0 && bmm_id == BMM150_CHIP_ID_VAL) {
		if (aux_read_block(i2c_bus, 0x5DU, (uint8_t *)&trim, sizeof(trim)) == 0) {
			trim.z4 = (int16_t)sys_le16_to_cpu((uint16_t)trim.z4);
			trim.z2 = (int16_t)sys_le16_to_cpu((uint16_t)trim.z2);
			trim.z1 = sys_le16_to_cpu(trim.z1);
			trim.xyz1 = sys_le16_to_cpu(trim.xyz1);
			trim.z3 = (int16_t)sys_le16_to_cpu((uint16_t)trim.z3);
		}
		/* Regular preset: REP_XY = 9 (0x04), REP_Z = 15 (0x0E), Normal 30 Hz (0x38) */
		(void)aux_write_reg(i2c_bus, 0x51U, 0x04U);
		(void)aux_write_reg(i2c_bus, 0x52U, 0x0EU);
		(void)aux_write_reg(i2c_bus, 0x4CU, 0x38U);
		bmm_ok = true;
	}

	/* Prime first 8-byte Aux read of BMM150 DATA (0x42..0x49 -> BMI270 DATA_0..DATA_7) */
	(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x4CU, 0x83U);
	(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x4DU, 0x42U);
	k_msleep(12);

	/* Cube model geometry: 8 vertices (+/-27) & 6 outward-CCW colored faces */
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

	float qw = 1.0f, qx = 0.0f, qy = 0.0f, qz = 0.0f;
	float int_ex = 0.0f, int_ey = 0.0f, int_ez = 0.0f;
	float yaw_zero_rad = 0.0f;
	bool quat_seeded = false;
	bool request_yaw_zero = false;

	/* Live min/max hard-iron auto-calibration in screen frame (cancels U7 buzzer magnet) */
	float mag_min[3] = {  1e6f,  1e6f,  1e6f };
	float mag_max[3] = { -1e6f, -1e6f, -1e6f };
	float mag_off[3] = {  0.0f,  0.0f,  0.0f };
	bool mag_cal_ready = false;

	char text_acc[32] = "A:+0.0 +0.0 +9.8";
	char text_mag[32] = "M:  +0   +0   +0";

	uint8_t prev_btns = (read_btns_fn != NULL) ? read_btns_fn() : 0U;
	char rtt_cmd[32];
	size_t rtt_len = 0U;

	int64_t last_text_ms = 0;
	int64_t last_vcom_ms = k_uptime_get();
	int64_t stat_start_ms = last_vcom_ms;
	uint32_t stat_frames = 0U;
	uint32_t stat_dirty_sum = 0U;
	uint32_t prev_imu_cyc = k_cycle_get_32();

	/* Force clean initial full Paper-White frame */
	lpm_fb_clear(LPM_WHITE);
	(void)lpm013m126a_flush_fb();

	bool running = true;

	while (running) {
		uint32_t frame_start_cyc = k_cycle_get_32();

		/* 1. Single zero-sleep 20-byte burst read (BMM150 8B + Accel 6B + Gyro 6B) */
		uint8_t raw[20];
		float ax_scr = 0.0f, ay_scr = 0.0f, az_scr = 9.81f;
		float gx_scr = 0.0f, gy_scr = 0.0f, gz_scr = 0.0f;
		float mx_disp = 0.0f, my_disp = 0.0f, mz_disp = 0.0f;

		if (i2c_burst_read(i2c_bus, BMI270_I2C_ADDR, 0x04U, raw, sizeof(raw)) == 0) {
			/* Immediately kick off next background BMM150 Aux fetch (0x42..0x49) */
			if (bmm_ok) {
				(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x4DU, 0x42U);
			}

			int16_t raw_ax = (int16_t)sys_get_le16(&raw[8]);
			int16_t raw_ay = (int16_t)sys_get_le16(&raw[10]);
			int16_t raw_az = (int16_t)sys_get_le16(&raw[12]);
			int16_t raw_gx = (int16_t)sys_get_le16(&raw[14]);
			int16_t raw_gy = (int16_t)sys_get_le16(&raw[16]);
			int16_t raw_gz = (int16_t)sys_get_le16(&raw[18]);

			float ax_s = (float)raw_ax * ACC_LSB_TO_MS2;
			float ay_s = (float)raw_ay * ACC_LSB_TO_MS2;
			float az_s = (float)raw_az * ACC_LSB_TO_MS2;
			float gx_s = (float)raw_gx * GYR_LSB_TO_RADS;
			float gy_s = (float)raw_gy * GYR_LSB_TO_RADS;
			float gz_s = (float)raw_gz * GYR_LSB_TO_RADS;

			/* BMI270 (Pin 1 NE on F.Cu) -> 90 deg CW watch screen frame (det = +1) */
			ax_scr = -ax_s;
			ay_scr =  ay_s;
			az_scr = -az_s;
			gx_scr = -gx_s;
			gy_scr =  gy_s;
			gz_scr = -gz_s;

			if (bmm_ok) {
				int16_t rx = (int16_t)(((int16_t)(int8_t)raw[1] << 5) |
						       (raw[0] >> 3));
				int16_t ry = (int16_t)(((int16_t)(int8_t)raw[3] << 5) |
						       (raw[2] >> 3));
				int16_t rz = (int16_t)(((int16_t)(int8_t)raw[5] << 7) |
						       (raw[4] >> 1));
				uint16_t rhall = (uint16_t)(((uint16_t)raw[7] << 6) |
							    (raw[6] >> 2));

				float mx_s = bmm150_comp_xy_ut(&trim, rx, rhall, true);
				float my_s = bmm150_comp_xy_ut(&trim, ry, rhall, false);
				float mz_s = bmm150_comp_z_ut(&trim, rz, rhall);

				/* BMM150 WLCSP-12 (A1 NE on F.Cu) -> watch screen frame (det = +1) */
				float m_scr[3] = { -mx_s, -my_s, mz_s };
				float m_mag = sqrtf(m_scr[0] * m_scr[0] +
						    m_scr[1] * m_scr[1] +
						    m_scr[2] * m_scr[2]);

				/* Update hard-iron min/max envelope for plausible ambient readings */
				if (m_mag > 5.0f && m_mag < 1200.0f) {
					int axes_ready = 0;

					for (int k = 0; k < 3; k++) {
						if (m_scr[k] < mag_min[k]) {
							mag_min[k] = m_scr[k];
						}
						if (m_scr[k] > mag_max[k]) {
							mag_max[k] = m_scr[k];
						}
						float span = mag_max[k] - mag_min[k];

						if (span >= 25.0f) {
							mag_off[k] = 0.5f * (mag_min[k] + mag_max[k]);
							axes_ready++;
						}
					}
					if (axes_ready >= 2) {
						mag_cal_ready = true;
					}
				}

				mx_disp = m_scr[0] - mag_off[0];
				my_disp = m_scr[1] - mag_off[1];
				mz_disp = m_scr[2] - mag_off[2];
			}
		}

		/* 2. 9-Axis Mahony Quaternion AHRS Update */
		uint32_t now_cyc = k_cycle_get_32();
		float dt = (float)k_cyc_to_us_floor32(now_cyc - prev_imu_cyc) * 1.0e-6f;

		prev_imu_cyc = now_cyc;
		if (dt <= 0.0f || dt > 0.2f) {
			dt = 0.02f;
		}

		if (!quat_seeded) {
			init_quat_from_gravity(ax_scr, ay_scr, az_scr, &qw, &qx, &qy, &qz);
			quat_seeded = true;
		} else {
			float ex = 0.0f, ey = 0.0f, ez = 0.0f;

			/* Gravity correction (gated to 0.5g..1.6g so linear shake doesn't tilt) */
			float anorm = sqrtf(ax_scr * ax_scr + ay_scr * ay_scr + az_scr * az_scr);

			if (anorm > 4.9f && anorm < 15.7f) {
				float axn = ax_scr / anorm;
				float ayn = ay_scr / anorm;
				float azn = az_scr / anorm;

				/* Predicted Up (+Z_world) in screen frame: R^T * (0, 0, 1) */
				float vx = 2.0f * (qx * qz - qw * qy);
				float vy = 2.0f * (qy * qz + qw * qx);
				float vz = qw * qw - qx * qx - qy * qy + qz * qz;

				ex += (ayn * vz - azn * vy) * 2.5f;
				ey += (azn * vx - axn * vz) * 2.5f;
				ez += (axn * vy - ayn * vx) * 2.5f;
			}

			/* Geomagnetic heading correction (active once hard-iron offset observed) */
			if (bmm_ok && mag_cal_ready) {
				float mnorm = sqrtf(mx_disp * mx_disp +
						    my_disp * my_disp +
						    mz_disp * mz_disp);
				if (mnorm > 8.0f && mnorm < 120.0f) {
					float mxn = mx_disp / mnorm;
					float myn = my_disp / mnorm;
					float mzn = mz_disp / mnorm;

					/* Rotate m_norm to world frame: h = R * m */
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

					/* Transform reference (0, by, bz) back to screen: R^T * b */
					float wx = r10 * by + r20 * bz;
					float wy = r11 * by + r21 * bz;
					float wz = r12 * by + r22 * bz;

					ex += (myn * wz - mzn * wy) * 1.2f;
					ey += (mzn * wx - mxn * wz) * 1.2f;
					ez += (mxn * wy - myn * wx) * 1.2f;
				}
			}

			/* Integral gyro-bias feedback (clamped) */
			const float ki = 0.05f;

			int_ex = CLAMP(int_ex + ki * ex * dt, -0.25f, 0.25f);
			int_ey = CLAMP(int_ey + ki * ey * dt, -0.25f, 0.25f);
			int_ez = CLAMP(int_ez + ki * ez * dt, -0.25f, 0.25f);

			float wx_tot = gx_scr + ex + int_ex;
			float wy_tot = gy_scr + ey + int_ey;
			float wz_tot = gz_scr + ez + int_ez;

			/* Integrate q_dot = 0.5 * q (x) (0, w_tot) */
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
			/* Extract current world yaw of +Y_scr and zero it */
			float y_wx = 2.0f * (qx * qy - qw * qz);
			float y_wy = 1.0f - 2.0f * (qx * qx + qz * qz);

			yaw_zero_rad = atan2f(-y_wx, y_wy);
			request_yaw_zero = false;
			printk("\n[CUBE] Yaw re-centered.\n");
		}

		/* Apply optional user yaw-zero around world Z: q_eff = q_yaw(-yaw_zero) (x) q */
		float half_yz = -0.5f * yaw_zero_rad;
		float cz = cosf(half_yz);
		float sz = sinf(half_yz);
		float eqw = cz * qw - sz * qz;
		float eqx = cz * qx - sz * qy;
		float eqy = cz * qy + sz * qx;
		float eqz = cz * qz + sz * qw;

		/*
		 * 3. Transform world-space cube into watch screen frame: v_scr = R(q_eff)^T * v_world
		 *    so the 3D colored cube stays anchored in 3D space as you rotate the watch!
		 */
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

		/* 4. Render onto Paper-White background */
		lpm_fb_clear(LPM_WHITE);

		/* Sort visible front-facing quads back-to-front (exact perspective 2D winding) */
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

		/* Crisp 1px divider + bold 2x Accelerometer & Magnetometer readout below cube */
		lpm_fb_fill_rect(6U, 123U, 164U, 1U, LPM_BLACK);

		int64_t now_ms = k_uptime_get();

		if ((now_ms - last_text_ms) >= 100) {
			char ax_b[8], ay_b[8], az_b[8];
			char mx_b[8], my_b[8], mz_b[8];

			format_acc_axis(ax_b, sizeof(ax_b), ax_scr);
			format_acc_axis(ay_b, sizeof(ay_b), ay_scr);
			format_acc_axis(az_b, sizeof(az_b), az_scr);
			snprintf(text_acc, sizeof(text_acc), "A:%s %s %s", ax_b, ay_b, az_b);

			format_mag_axis(mx_b, sizeof(mx_b), mx_disp);
			format_mag_axis(my_b, sizeof(my_b), my_disp);
			format_mag_axis(mz_b, sizeof(mz_b), mz_disp);
			snprintf(text_mag, sizeof(text_mag), "M:%s %s %s", mx_b, my_b, mz_b);

			last_text_ms = now_ms;
		}

		lpm_fb_draw_text_compact2x(14U, 129U, text_acc, LPM_BLACK, LPM_WHITE);
		lpm_fb_draw_text_compact2x(7U, 150U, text_mag, LPM_BLACK, LPM_WHITE);

		/* 5. Symmetric 2.0 Hz VCOM polarity + JDI Section 6.2 dirty-line EasyDMA flush */
		bool flip_vcom = false;

		if ((now_ms - last_vcom_ms) >= 250) {
			flip_vcom = true;
			last_vcom_ms = now_ms;
		}

		int dirty_lines = 0;

		(void)lpm013m126a_flush_dirty(flip_vcom, &dirty_lines);
		stat_frames++;
		stat_dirty_sum += (uint32_t)dirty_lines;

		/* Periodic 2-second RTT FPS + sensor telemetry log */
		if ((now_ms - stat_start_ms) >= 2000 && stat_frames > 0U) {
			double fps = ((double)stat_frames * 1000.0) / (double)(now_ms - stat_start_ms);
			uint32_t avg_lines = stat_dirty_sum / stat_frames;

			printk("[CUBE] %.1f FPS (avg %u/176 lines) | %s m/s^2 | %s uT (%s)\n",
			       fps, avg_lines, text_acc, text_mag,
			       mag_cal_ready ? "9-DOF locked" : "6-DOF, rotate to cal mag");
			stat_start_ms = now_ms;
			stat_frames = 0U;
			stat_dirty_sum = 0U;
		}

		/* 6. Non-blocking RTT console & button poll */
		char rx_ch[16];
		unsigned int n = SEGGER_RTT_Read(0U, rx_ch, sizeof(rx_ch));

		for (unsigned int i = 0U; i < n; i++) {
			char ch = rx_ch[i];

			if (ch == '\r' || ch == '\n') {
				rtt_cmd[rtt_len] = '\0';
				if (rtt_len > 0U) {
					for (size_t k = 0U; k < rtt_len; k++) {
						rtt_cmd[k] = (char)tolower((unsigned char)rtt_cmd[k]);
					}
					if (strcmp(rtt_cmd, "c") == 0 ||
					    strcmp(rtt_cmd, "cal") == 0 ||
					    strcmp(rtt_cmd, "center") == 0) {
						request_yaw_zero = true;
					} else if (strcmp(rtt_cmd, "q") == 0 ||
						   strcmp(rtt_cmd, "quit") == 0 ||
						   strcmp(rtt_cmd, "exit") == 0 ||
						   strcmp(rtt_cmd, "cube") == 0) {
						running = false;
					} else {
						printk("[CUBE] 'c'=center yaw, 'q'=exit to dashboard\n");
					}
				}
				rtt_len = 0U;
			} else if ((ch == '\b' || ch == 0x7FU) && rtt_len > 0U) {
				rtt_len--;
			} else if (rtt_len < (sizeof(rtt_cmd) - 1U) && (unsigned char)ch >= 0x20U) {
				rtt_cmd[rtt_len++] = ch;
			}
		}

		if (read_btns_fn != NULL) {
			uint8_t cur_btns = read_btns_fn();
			uint8_t rising = (uint8_t)(cur_btns & ~prev_btns);

			prev_btns = cur_btns;
			if ((rising & BIT(0)) != 0U) {
				request_yaw_zero = true; /* SW_1 re-centers yaw */
			}
			if ((rising & (BIT(2) | BIT(3))) != 0U) {
				running = false; /* SW_3 / SW_4 exits back to dashboard */
			}
		}

		/* 7. Frame-rate limiter: cap at 60.0 FPS (16,667 us min period) */
		uint32_t elapsed_us = k_cyc_to_us_floor32(k_cycle_get_32() - frame_start_cyc);

		if (elapsed_us < MIN_FRAME_PERIOD_US) {
			uint32_t rem_us = MIN_FRAME_PERIOD_US - elapsed_us;

			if (rem_us > 1500U) {
				k_usleep((int32_t)(rem_us - 400U));
			}
			while (k_cyc_to_us_floor32(k_cycle_get_32() - frame_start_cyc) <
			       MIN_FRAME_PERIOD_US) {
				k_busy_wait(20U);
			}
		}
	}

	/* Put BMM150 back into low-power Sleep & restore BMI270 registers */
	if (bmm_ok) {
		(void)aux_write_reg(i2c_bus, 0x4CU, 0x06U); /* BMM150 Sleep mode */
	}
	(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x40U, orig_acc_conf);
	(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x41U, orig_acc_range);
	(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x42U, orig_gyr_conf);
	(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x43U, orig_gyr_range);
	(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x6BU, orig_if_conf);
	(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x7DU, orig_pwr_ctrl);
	(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x7CU, orig_pwr_conf);

	printk("[CUBE] Exited 3D Cube Mode — returning to dashboard.\n");
}
