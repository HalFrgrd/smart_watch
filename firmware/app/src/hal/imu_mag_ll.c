/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Low-Level 9-Axis IMU + Magnetometer HAL (U5 BMI270 @ 0x68 + U9 BMM150 @ 0x12)
 *
 * Coordinate Frame (copper-verified rev13 F.Cu + B.Cu 90 deg CW LCD):
 *   - BMI270 LGA-14 (U5 on F.Cu, Pin 1 NE):
 *       acc_scr / gyr_scr = (-X_bmi, +Y_bmi, -Z_bmi)   [det = +1]
 *   - BMM150 WLCSP-12 flip-chip (U9 on F.Cu, A1 NE):
 *       mag_scr           = (-X_bmm, -Y_bmm, +Z_bmm)   [det = +1]
 */

#include "hal/imu_mag_ll.h"
#include "hal/bmi270_wearable_fw.h"

#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/util.h>

#define BMI270_I2C_ADDR         0x68U
#define BMM150_I2C_ADDR         0x12U
#define BMM150_CHIP_ID_VAL      0x32U
#define BMM150_XY_OVERFLOW_VAL  (-4096)
#define BMM150_Z_OVERFLOW_VAL   (-16384)

/* BMI270 Wearable Mode register addresses */
#define BMI2_REG_INT_STATUS_0   0x1CU
#define BMI2_REG_SC_OUT_0       0x1EU
#define BMI2_REG_WR_GEST_ACT    0x20U
#define BMI2_REG_INTERNAL_STAT  0x21U
#define BMI2_REG_FEAT_PAGE      0x2FU
#define BMI2_REG_FEATURES       0x30U
#define BMI2_REG_ACC_CONF       0x40U
#define BMI2_REG_ACC_RANGE      0x41U
#define BMI2_REG_INT1_IO_CTRL   0x53U
#define BMI2_REG_INT_LATCH      0x55U
#define BMI2_REG_INT1_MAP_FEAT  0x56U
#define BMI2_REG_INIT_CTRL      0x59U
#define BMI2_REG_INIT_ADDR_0    0x5BU
#define BMI2_REG_INIT_ADDR_1    0x5CU
#define BMI2_REG_INIT_DATA      0x5EU
#define BMI2_REG_PWR_CONF       0x7CU
#define BMI2_REG_PWR_CTRL       0x7DU
#define BMI2_REG_CMD            0x7EU

/* +/-4g -> 4 * 9.80665 / 32768 m/s^2/LSB; +/-2000 dps -> (2000/32768)*(pi/180) rad/s/LSB */
#define ACC_LSB_TO_MS2          0.0011971008f
#define GYR_LSB_TO_RADS         0.0010652644f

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

static const struct device *const i2c_bus = DEVICE_DT_GET(DT_NODELABEL(i2c20));
static const struct device *const bmi_dev = DEVICE_DT_GET(DT_NODELABEL(bmi270));
static K_MUTEX_DEFINE(imu_bus_mutex);

static struct bmm150_trim_regs bmm_trim;
static bool bmm_present;
static bool wearable_ready;
static bool mag_streaming;
static bool aps_enabled;
static uint8_t saved_if_conf;

static int aux_wait_idle(void)
{
	uint8_t status = 0U;

	for (int i = 0; i < 10; i++) {
		k_msleep(1);
		if (i2c_reg_read_byte(i2c_bus, BMI270_I2C_ADDR, 0x03U, &status) == 0 &&
		    (status & BIT(2)) == 0U) {
			return 0;
		}
	}
	return -EBUSY;
}

static int aux_write_reg(uint8_t reg, uint8_t val)
{
	int ret = i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x4CU, 0x80U);

	if (ret != 0) {
		return ret;
	}
	ret = i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x4FU, val);
	if (ret != 0) {
		return ret;
	}
	ret = i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x4EU, reg);
	if (ret != 0) {
		return ret;
	}
	k_msleep(2);
	(void)aux_wait_idle();
	return 0;
}

static int aux_read_block(uint8_t start_reg, uint8_t *dst, size_t len)
{
	size_t done = 0U;
	/* 0x8F: aux_manual_en (BIT 7) | man_rd_burst=8B (bits 3:2 = 11b) | aux_rd_burst=8B (bits 1:0 = 11b) */
	int ret = i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x4CU, 0x8FU);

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
		k_msleep(2);
		(void)aux_wait_idle();
		ret = i2c_burst_read(i2c_bus, BMI270_I2C_ADDR, 0x04U, chunk, 8U);
		if (ret != 0) {
			return ret;
		}
		memcpy(&dst[done], chunk, take);
		done += take;
	}

	return 0;
}

static void bmm150_load_trim_locked(void)
{
	if (aux_read_block(0x5DU, (uint8_t *)&bmm_trim, sizeof(bmm_trim)) == 0) {
		bmm_trim.z4 = (int16_t)sys_le16_to_cpu((uint16_t)bmm_trim.z4);
		bmm_trim.z2 = (int16_t)sys_le16_to_cpu((uint16_t)bmm_trim.z2);
		bmm_trim.z1 = sys_le16_to_cpu(bmm_trim.z1);
		bmm_trim.xyz1 = sys_le16_to_cpu(bmm_trim.xyz1);
		bmm_trim.z3 = (int16_t)sys_le16_to_cpu((uint16_t)bmm_trim.z3);
	}
}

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

static int bmi2_i2c_write_ram(uint8_t reg, const uint8_t *data, size_t len)
{
	uint8_t buf[1 + 32];

	if (len > 32U) {
		return -EINVAL;
	}
	buf[0] = reg;
	if (len > 0U && data != NULL) {
		memcpy(&buf[1], data, len);
	}
	return i2c_write(i2c_bus, buf, 1U + len, BMI270_I2C_ADDR);
}

static int bmi270_load_wearable_firmware_locked(void)
{
	/* Soft-reset BMI270 so we cleanly replace Zephyr's maximum_fifo blob */
	int ret = i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, BMI2_REG_CMD, 0xB6U);

	if (ret != 0) {
		return ret;
	}
	k_msleep(3);

	/* Disable advanced power save before uploading config file */
	ret = i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x7CU, 0x00U);
	if (ret != 0) {
		return ret;
	}
	k_busy_wait(500U);

	/* Prepare config upload (INIT_CTRL = 0x00) */
	ret = i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, BMI2_REG_INIT_CTRL, 0x00U);
	if (ret != 0) {
		return ret;
	}
	k_busy_wait(50U);

	/*
	 * Stream 8192-byte official Bosch Wearable config blob in 32-byte chunks.
	 * Copy each chunk into a single contiguous RAM buffer `[reg, data...]`
	 * because nRF54L15 TWIM EasyDMA requires SRAM source buffers and single-frame
	 * register+payload writes (matching Zephyr's bmi270_i2c.c).
	 */
	for (size_t off = 0U; off < sizeof(bmi270_wearable_fw); off += 32U) {
		uint16_t word_addr = (uint16_t)(off >> 1);
		uint8_t addr_pair[2] = {
			(uint8_t)(word_addr & 0x0FU),
			(uint8_t)(word_addr >> 4),
		};

		ret = bmi2_i2c_write_ram(BMI2_REG_INIT_ADDR_0, addr_pair, sizeof(addr_pair));
		if (ret != 0) {
			return ret;
		}
		k_busy_wait(20U);
		ret = bmi2_i2c_write_ram(BMI2_REG_INIT_DATA, &bmi270_wearable_fw[off], 32U);
		if (ret != 0) {
			return ret;
		}
		k_busy_wait(20U);
	}

	/* Commit config file (INIT_CTRL = 0x01) and wait for DSP init_ok (0x01) */
	ret = i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, BMI2_REG_INIT_CTRL, 0x01U);
	if (ret != 0) {
		return ret;
	}

	uint8_t internal_stat = 0U;

	for (int retry = 0; retry < 15; retry++) {
		k_msleep(10);
		ret = i2c_reg_read_byte(i2c_bus, BMI270_I2C_ADDR, BMI2_REG_INTERNAL_STAT,
					&internal_stat);
		if (ret == 0 && (internal_stat & 0x0FU) == 0x01U) {
			break;
		}
	}
	if ((internal_stat & 0x0FU) != 0x01U) {
		return -EIO;
	}

	/* Enable Wearable DSP features on Page 6: Step Counter (WM=20), Step Activity, Wrist Gesture */
	uint8_t feat[16];

	ret = i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, BMI2_REG_FEAT_PAGE, 6U);
	if (ret == 0) {
		k_busy_wait(50U);
		ret = i2c_burst_read(i2c_bus, BMI270_I2C_ADDR, BMI2_REG_FEATURES, feat, sizeof(feat));
	}
	if (ret == 0) {
		/* Page 6: Step Counter/Activity @ 0x02..0x03 (WM=1 => 20 steps, EN=0x30), Wrist Gest @ 0x06 (EN=0x20) */
		feat[2] = 0x01U;
		feat[3] = (uint8_t)((feat[3] & ~0x03U) | 0x30U);
		feat[6] |= 0x20U;
		ret = bmi2_i2c_write_ram(BMI2_REG_FEATURES, feat, sizeof(feat));
		k_busy_wait(50U);
	}

	/* Enable Wearable DSP feature on Page 7: Wrist Wear Wakeup @ 0x00 (EN=0x10) */
	if (ret == 0) {
		ret = i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, BMI2_REG_FEAT_PAGE, 7U);
	}
	if (ret == 0) {
		k_busy_wait(50U);
		ret = i2c_burst_read(i2c_bus, BMI270_I2C_ADDR, BMI2_REG_FEATURES, feat, sizeof(feat));
	}
	if (ret == 0) {
		feat[0] |= 0x10U;
		ret = bmi2_i2c_write_ram(BMI2_REG_FEATURES, feat, sizeof(feat));
		k_busy_wait(50U);
	}

	/* Park FEAT_PAGE at Page 0 permanently so feature output reads work even in adv_power_save */
	if (ret == 0) {
		ret = i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, BMI2_REG_FEAT_PAGE, 0U);
		k_busy_wait(50U);
	}

	/* Configure INT1 (P1.05): active-high push-pull, non-latched pulse, map all 4 wearable IRQs */
	if (ret == 0) {
		(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, BMI2_REG_INT1_IO_CTRL, 0x0AU);
		(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, BMI2_REG_INT_LATCH, 0x00U);
		(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, BMI2_REG_INT1_MAP_FEAT,
					 IMU_WEAR_INT_STEP_CNT | IMU_WEAR_INT_STEP_ACT |
					 IMU_WEAR_INT_WRIST_WAKE | IMU_WEAR_INT_WRIST_GEST);
	}

	return ret;
}

int imu_mag_ll_init(void)
{
	if (!device_is_ready(i2c_bus) || !device_is_ready(bmi_dev)) {
		return -ENODEV;
	}

	(void)k_mutex_lock(&imu_bus_mutex, K_FOREVER);

	/* Load official Bosch 8 KB Wearable config blob & enable Step/Activity/Wrist DSP */
	wearable_ready = (bmi270_load_wearable_firmware_locked() == 0);

	/* Ensure adv_power_save = 0 before accessing BMI270 Aux I2C registers */
	(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x7CU, 0x02U);
	k_busy_wait(500U);

	(void)i2c_reg_read_byte(i2c_bus, BMI270_I2C_ADDR, 0x6BU, &saved_if_conf);
	(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x68U, 0x00U); /* External 4.7k Aux PU */
	(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x6BU, saved_if_conf | BIT(5));
	(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x7DU, 0x05U); /* Accel + Aux ON */
	(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x4BU, (uint8_t)(BMM150_I2C_ADDR << 1));
	(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x4CU, 0x8FU);
	k_msleep(4);

	/* Wake BMM150 briefly to verify Chip ID (0x32) and cache factory trim once at boot */
	memset(&bmm_trim, 0, sizeof(bmm_trim));
	(void)aux_write_reg(0x4BU, 0x01U);
	k_msleep(4);

	uint8_t bmm_id = 0U;

	if (aux_read_block(0x40U, &bmm_id, 1U) == 0 && bmm_id == BMM150_CHIP_ID_VAL) {
		bmm150_load_trim_locked();
		bmm_present = true;
		/* Park BMM150 in ~1 uA Suspend Mode (Power Control bit = 0) until leased! */
		(void)aux_write_reg(0x4BU, 0x00U);
	}

	(void)k_mutex_unlock(&imu_bus_mutex);

	/* Enter default ultra-low-power watchface idle state */
	return imu_mag_ll_enter_idle_low_power();
}

bool imu_mag_ll_has_bmm150(void)
{
	return bmm_present;
}

bool imu_mag_ll_wearable_ready(void)
{
	return wearable_ready;
}

int imu_mag_ll_enter_9dof_fast(bool enable_mag)
{
	if (!device_is_ready(i2c_bus)) {
		return -ENODEV;
	}

	(void)k_mutex_lock(&imu_bus_mutex, K_FOREVER);

	(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, BMI2_REG_PWR_CONF, 0x00U); /* adv_power_save = 0 */
	k_busy_wait(500U);
	aps_enabled = false;

	uint8_t pwr_ctrl = 0x0EU; /* Temp + Accel + Gyro ON */

	if (enable_mag) {
		pwr_ctrl |= 0x01U; /* Aux I2C ON */
		(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x68U, 0x00U);
		(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x6BU, saved_if_conf | BIT(5));
	}

	(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x7DU, pwr_ctrl);
	(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x40U, 0xA9U); /* Accel 200 Hz perf */
	(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x41U, 0x01U); /* Accel +/-4g */
	(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x42U, 0xE9U); /* Gyro 200 Hz perf */
	(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x43U, 0x00U); /* Gyro +/-2000 dps */
	k_msleep(5);

	mag_streaming = false;
	if (enable_mag) {
		(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x4BU,
					 (uint8_t)(BMM150_I2C_ADDR << 1));
		(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x4CU, 0x80U);
		k_msleep(3);

		/* Wake BMM150 from Suspend -> Sleep -> Regular 30 Hz Continuous Normal Mode */
		(void)aux_write_reg(0x4BU, 0x01U);
		k_msleep(5);

		uint8_t bmm_id = 0U;

		if (aux_read_block(0x40U, &bmm_id, 1U) == 0 && bmm_id == BMM150_CHIP_ID_VAL) {
			bmm_present = true;
			if (bmm_trim.xyz1 == 0U) {
				bmm150_load_trim_locked();
			}
		}

		if (bmm_present) {
			(void)aux_write_reg(0x51U, 0x04U); /* REP_XY = 9 */
			(void)aux_write_reg(0x52U, 0x0EU); /* REP_Z  = 15 */
			(void)aux_write_reg(0x4CU, 0x38U); /* ODR = 30 Hz Normal */

			/* Prime first 8-byte Aux read of BMM150 DATA (0x42..0x49) */
			(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x4CU, 0x8FU);
			(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x4DU, 0x42U);
			k_msleep(12);
			mag_streaming = true;
		}
	}

	(void)k_mutex_unlock(&imu_bus_mutex);
	return 0;
}

int imu_mag_ll_enter_idle_low_power(void)
{
	if (!device_is_ready(i2c_bus)) {
		return -ENODEV;
	}

	(void)k_mutex_lock(&imu_bus_mutex, K_FOREVER);

	(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x7CU, 0x02U);
	k_busy_wait(500U);

	if (mag_streaming && bmm_present) {
		/* Put BMM150 into ~1 uA Suspend Mode (0x4B = 0x00) */
		(void)aux_write_reg(0x4BU, 0x00U);
	}
	mag_streaming = false;

	/*
	 * Disable Aux + Gyro; keep Accel in low-power 50 Hz norm_avg4 mode (~30 uA)
	 * so Bosch Wearable DSP (Step Counter, Activity, Wrist Wake/Gestures)
	 * remains continuously active with 4-sample averaging against desk vibrations.
	 */
	(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x6BU, saved_if_conf);
	(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, BMI2_REG_ACC_CONF, 0x27U);  /* acc_filter_perf=0, bwp=avg4, 50Hz */
	(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, BMI2_REG_ACC_RANGE, 0x01U); /* +/-4g */
	(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, BMI2_REG_PWR_CTRL, 0x04U);  /* Accel ONLY */
	(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, BMI2_REG_PWR_CONF, 0x03U);  /* adv_power_save = 1 */
	k_busy_wait(500U);
	aps_enabled = true;

	(void)k_mutex_unlock(&imu_bus_mutex);
	return 0;
}

int imu_mag_ll_enter_suspend(void)
{
	if (!device_is_ready(i2c_bus)) {
		return -ENODEV;
	}

	(void)k_mutex_lock(&imu_bus_mutex, K_FOREVER);

	/* Wake I2C config interface briefly if APS was active before updating power registers */
	(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, BMI2_REG_PWR_CONF, 0x00U);
	k_busy_wait(500U);

	if (mag_streaming && bmm_present) {
		(void)aux_write_reg(0x4BU, 0x00U);
	}
	mag_streaming = false;

	/*
	 * BMI270 Suspend Mode (~3 uA): disable Accel, Gyro, Temp, and Aux I2C,
	 * then re-enable adv_power_save=1 (config RAM & step counter retained).
	 */
	(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x6BU, saved_if_conf);
	(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, BMI2_REG_PWR_CTRL, 0x00U);
	(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, BMI2_REG_PWR_CONF, 0x01U);
	k_busy_wait(500U);
	aps_enabled = true;

	(void)k_mutex_unlock(&imu_bus_mutex);
	return 0;
}

int imu_mag_ll_read_9dof_screen(struct imu_9dof_sample *out)
{
	if (out == NULL || !device_is_ready(i2c_bus)) {
		return -EINVAL;
	}

	uint8_t raw[20];
	bool with_mag;
	int ret;

	(void)k_mutex_lock(&imu_bus_mutex, K_FOREVER);
	with_mag = mag_streaming && bmm_present;
	if (with_mag) {
		ret = i2c_burst_read(i2c_bus, BMI270_I2C_ADDR, 0x04U, raw, sizeof(raw));
		if (ret == 0) {
			(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, 0x4DU, 0x42U);
		}
	} else {
		ret = i2c_burst_read(i2c_bus, BMI270_I2C_ADDR, 0x0CU, &raw[8], 12U);
	}
	(void)k_mutex_unlock(&imu_bus_mutex);

	if (ret != 0) {
		return ret;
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
	out->ax_ms2  = -ax_s;
	out->ay_ms2  =  ay_s;
	out->az_ms2  = -az_s;
	out->gx_rads = -gx_s;
	out->gy_rads =  gy_s;
	out->gz_rads = -gz_s;

	if (with_mag) {
		int16_t rx = (int16_t)(((int16_t)(int8_t)raw[1] << 5) | (raw[0] >> 3));
		int16_t ry = (int16_t)(((int16_t)(int8_t)raw[3] << 5) | (raw[2] >> 3));
		int16_t rz = (int16_t)(((int16_t)(int8_t)raw[5] << 7) | (raw[4] >> 1));
		uint16_t rhall = (uint16_t)(((uint16_t)raw[7] << 6) | (raw[6] >> 2));

		if (rhall == 0U || (rx == 0 && ry == 0 && rz == 0)) {
			out->mx_ut = 0.0f;
			out->my_ut = 0.0f;
			out->mz_ut = 0.0f;
			out->mag_valid = false;
		} else {
			float mx_s = bmm150_comp_xy_ut(&bmm_trim, rx, rhall, true);
			float my_s = bmm150_comp_xy_ut(&bmm_trim, ry, rhall, false);
			float mz_s = bmm150_comp_z_ut(&bmm_trim, rz, rhall);

			/* BMM150 WLCSP-12 (A1 NE on F.Cu) -> watch screen frame (det = +1) */
			out->mx_ut = -mx_s;
			out->my_ut = -my_s;
			out->mz_ut =  mz_s;
			out->mag_valid = true;
		}
	} else {
		out->mx_ut = 0.0f;
		out->my_ut = 0.0f;
		out->mz_ut = 0.0f;
		out->mag_valid = false;
	}

	return 0;
}

int imu_mag_ll_read_wearable_status(struct imu_wearable_status *out)
{
	if (out == NULL || !device_is_ready(i2c_bus)) {
		return -EINVAL;
	}
	if (!wearable_ready) {
		memset(out, 0, sizeof(*out));
		out->activity = IMU_ACT_UNKNOWN;
		out->gesture = IMU_GEST_UNKNOWN;
		return -ENOTSUP;
	}

	uint8_t int_stat = 0U;
	uint8_t internal_stat = 0U;
	uint8_t feat_a[8] = { 0 };
	uint8_t feat_b[8] = { 0 };

	(void)k_mutex_lock(&imu_bus_mutex, K_FOREVER);

	bool restore_aps = aps_enabled;

	/*
	 * Official Bosch BMI270_SensorAPI requirement (`bmi270_get_feature_data` in bmi270.c):
	 * Disable Advanced Power Save (`0x7C = 0x02`) and wait >= 450 us before accessing
	 * the paged FEATURES (`0x30..0x3F`) window, then restore APS afterward.
	 */
	if (restore_aps) {
		(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, BMI2_REG_PWR_CONF, 0x02U);
		k_busy_wait(500U);
	}

	int ret = i2c_reg_read_byte(i2c_bus, BMI270_I2C_ADDR, BMI2_REG_INT_STATUS_0, &int_stat);

	if (ret == 0) {
		ret = i2c_reg_read_byte(i2c_bus, BMI270_I2C_ADDR, BMI2_REG_INTERNAL_STAT,
					&internal_stat);
	}
	if (ret == 0) {
		ret = i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, BMI2_REG_FEAT_PAGE, 0U);
		k_busy_wait(10U);
	}
	if (ret == 0) {
		ret = i2c_burst_read(i2c_bus, BMI270_I2C_ADDR, BMI2_REG_FEATURES,
				     feat_a, sizeof(feat_a));
	}
	if (ret == 0) {
		ret = i2c_burst_read(i2c_bus, BMI270_I2C_ADDR, BMI2_REG_FEATURES,
				     feat_b, sizeof(feat_b));
	}

	if (restore_aps) {
		(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, BMI2_REG_PWR_CONF, 0x03U);
		k_busy_wait(500U);
	}

	(void)k_mutex_unlock(&imu_bus_mutex);

	if (ret != 0) {
		return ret;
	}
	if ((internal_stat & 0x0FU) != 0x01U) {
		return -EIO;
	}

	uint32_t steps_a = sys_get_le32(&feat_a[0]);
	uint32_t steps_b = sys_get_le32(&feat_b[0]);

	if (steps_b < steps_a || (steps_b - steps_a) > 4U) {
		return -EAGAIN;
	}

	out->int_status = int_stat;
	out->steps = steps_b;
	out->activity = (enum imu_activity)(feat_b[4] & 0x03U);
	out->gesture = (feat_b[6] <= (uint8_t)IMU_GEST_FLICK_OUT)
			       ? (enum imu_wrist_gesture)feat_b[6]
			       : IMU_GEST_UNKNOWN;
	return 0;
}

void imu_mag_ll_rtt_diag(void)
{
	if (!device_is_ready(i2c_bus)) {
		printk("[BMI] i2c20 not ready.\n");
		return;
	}

	uint8_t int_stat = 0U, sc0 = 0U, sc1 = 0U, wr_ga = 0U, istat = 0U;
	uint8_t fpage = 0U, acc_conf = 0U, acc_rng = 0U, pwr_conf = 0U, pwr_ctrl = 0U;
	uint8_t feat_aps0[8] = { 0 };
	uint32_t aps1_steps[8] = { 0 };
	uint32_t aps0_steps[8] = { 0 };

	(void)k_mutex_lock(&imu_bus_mutex, K_FOREVER);

	/* 1. Sample 8 back-to-back reads with APS=1 (0 us gap after 0x1C, old behavior) */
	(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, BMI2_REG_PWR_CONF, 0x03U);
	k_busy_wait(500U);
	for (int i = 0; i < 8; i++) {
		uint8_t dummy = 0U;
		uint8_t f[8] = { 0 };

		(void)i2c_reg_read_byte(i2c_bus, BMI270_I2C_ADDR, BMI2_REG_INT_STATUS_0, &dummy);
		(void)i2c_burst_read(i2c_bus, BMI270_I2C_ADDR, BMI2_REG_FEATURES, f, sizeof(f));
		aps1_steps[i] = sys_get_le32(&f[0]);
	}

	/* 2. Disable APS (0x7C = 0x02), wait 500 us, and sample 8 reads + control regs */
	(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, BMI2_REG_PWR_CONF, 0x02U);
	k_busy_wait(500U);

	(void)i2c_reg_read_byte(i2c_bus, BMI270_I2C_ADDR, BMI2_REG_INT_STATUS_0, &int_stat);
	(void)i2c_reg_read_byte(i2c_bus, BMI270_I2C_ADDR, BMI2_REG_SC_OUT_0, &sc0);
	(void)i2c_reg_read_byte(i2c_bus, BMI270_I2C_ADDR, (uint8_t)(BMI2_REG_SC_OUT_0 + 1U), &sc1);
	(void)i2c_reg_read_byte(i2c_bus, BMI270_I2C_ADDR, BMI2_REG_WR_GEST_ACT, &wr_ga);
	(void)i2c_reg_read_byte(i2c_bus, BMI270_I2C_ADDR, BMI2_REG_INTERNAL_STAT, &istat);
	(void)i2c_reg_read_byte(i2c_bus, BMI270_I2C_ADDR, BMI2_REG_FEAT_PAGE, &fpage);
	(void)i2c_reg_read_byte(i2c_bus, BMI270_I2C_ADDR, BMI2_REG_ACC_CONF, &acc_conf);
	(void)i2c_reg_read_byte(i2c_bus, BMI270_I2C_ADDR, BMI2_REG_ACC_RANGE, &acc_rng);
	(void)i2c_reg_read_byte(i2c_bus, BMI270_I2C_ADDR, BMI2_REG_PWR_CONF, &pwr_conf);
	(void)i2c_reg_read_byte(i2c_bus, BMI270_I2C_ADDR, BMI2_REG_PWR_CTRL, &pwr_ctrl);

	(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, BMI2_REG_FEAT_PAGE, 0U);
	k_busy_wait(10U);
	for (int i = 0; i < 8; i++) {
		(void)i2c_burst_read(i2c_bus, BMI270_I2C_ADDR, BMI2_REG_FEATURES,
				     feat_aps0, sizeof(feat_aps0));
		aps0_steps[i] = sys_get_le32(&feat_aps0[0]);
	}

	if (aps_enabled) {
		(void)i2c_reg_write_byte(i2c_bus, BMI270_I2C_ADDR, BMI2_REG_PWR_CONF, 0x03U);
		k_busy_wait(500U);
	}

	(void)k_mutex_unlock(&imu_bus_mutex);

	printk("\n--- BMI270 Wearable Hardware Register Diag ---\n");
	printk("  INTERNAL_STAT(0x21)=0x%02X (init_ok=%u odr50_err=%u remap_err=%u)\n",
	       istat, (unsigned int)(istat & 0x0FU),
	       (unsigned int)((istat >> 6) & 1U), (unsigned int)((istat >> 5) & 1U));
	printk("  ACC_CONF(0x40)=0x%02X | ACC_RANGE(0x41)=0x%02X | PWR_CONF(0x7C)=0x%02X | PWR_CTRL(0x7D)=0x%02X | aps_en=%u\n",
	       acc_conf, acc_rng, pwr_conf, pwr_ctrl, (unsigned int)aps_enabled);
	printk("  SC_OUT_0_1(0x1E..1F)=%u | WR_GEST_ACT(0x20)=0x%02X | FEAT_PAGE(0x2F)=%u\n",
	       (unsigned int)(((uint16_t)sc1 << 8) | sc0), wr_ga, fpage);
	printk("  PAGE0[0x30..37]: steps=%u act=%u gest=%u\n",
	       (unsigned int)sys_get_le32(&feat_aps0[0]),
	       (unsigned int)(feat_aps0[4] & 0x03U),
	       (unsigned int)feat_aps0[6]);
	printk("  APS=1 burst [0..7]: %u %u %u %u %u %u %u %u\n",
	       (unsigned int)aps1_steps[0], (unsigned int)aps1_steps[1],
	       (unsigned int)aps1_steps[2], (unsigned int)aps1_steps[3],
	       (unsigned int)aps1_steps[4], (unsigned int)aps1_steps[5],
	       (unsigned int)aps1_steps[6], (unsigned int)aps1_steps[7]);
	printk("  APS=0 burst [0..7]: %u %u %u %u %u %u %u %u\n",
	       (unsigned int)aps0_steps[0], (unsigned int)aps0_steps[1],
	       (unsigned int)aps0_steps[2], (unsigned int)aps0_steps[3],
	       (unsigned int)aps0_steps[4], (unsigned int)aps0_steps[5],
	       (unsigned int)aps0_steps[6], (unsigned int)aps0_steps[7]);
}
