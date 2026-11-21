/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * SmartWatch rev13 Hardware Bring-Up & Comprehensive Self-Test Suite
 * Target: U1 (HJSIP HJ-N54_SIP-L15 / Nordic nRF54L15)
 *
 * Streams live structured diagnostics over SEGGER RTT (`probe-rs run` / `probe-rs attach`),
 * renders a live 8-color status dashboard on the JDI LPM013M126A display (if connected),
 * exercises the WS2812B RGB LEDs and buzzer (if soldered), advertises over BLE ("SW-rev13"),
 * and continuously monitors buttons, sensors, and PMIC telemetry.
 */

#include <stdio.h>
#include <string.h>
#include <math.h>

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/flash.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/drivers/mfd/npm13xx.h>
#include <zephyr/drivers/pwm.h>
#include <zephyr/drivers/regulator.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/drivers/sensor/npm13xx_charger.h>
#include <zephyr/drivers/spi.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/hci.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/util.h>

#include "lpm013m126a.h"
#include "ws2812_nrf54.h"

/* =========================================================================
 * Compile-Time Hardware Safety & Pinout Assertions (rev13 Schematic)
 * ========================================================================= */
#define USER_NODE DT_PATH(zephyr_user)

BUILD_ASSERT(DT_GPIO_PIN(DT_NODELABEL(button1), gpios) == 4, "SW_1 must be P0.04");
BUILD_ASSERT(DT_GPIO_PIN(DT_NODELABEL(button2), gpios) == 7, "SW_2 must be P1.07");
BUILD_ASSERT((DT_GPIO_FLAGS(DT_NODELABEL(button2), gpios) & GPIO_PULL_UP) != 0,
	     "CRITICAL: SW_2 (P1.07 / SHPHLD) MUST keep GPIO_PULL_UP enabled!");
BUILD_ASSERT(DT_GPIO_PIN(DT_NODELABEL(button3), gpios) == 0, "SW_3 must be P0.00");
BUILD_ASSERT(DT_GPIO_PIN(DT_NODELABEL(button4), gpios) == 1, "SW_4 must be P0.01");
BUILD_ASSERT(DT_GPIO_PIN(DT_NODELABEL(bmi270), irq_gpios) == 5, "BMI270 INT1 must be P1.05");
BUILD_ASSERT(DT_GPIO_PIN(DT_NODELABEL(spi21), cs_gpios) == 10, "SPI_A CS must be P1.10");
BUILD_ASSERT(DT_GPIO_PIN(DT_NODELABEL(spi00), cs_gpios) == 10, "SPI_B CS_LCD must be P2.10");
BUILD_ASSERT(DT_GPIO_PIN(USER_NODE, lcd_disp_gpios) == 13, "LCD_DISP must be P1.13");
BUILD_ASSERT(DT_GPIO_PIN(USER_NODE, stm32_int_gpios) == 15, "STM32_INT must be P1.15");
BUILD_ASSERT(DT_GPIO_PIN(USER_NODE, led_data_gpios) == 7, "LED_DATA_IN must be P2.07");

/* =========================================================================
 * Device Handles & GPIO Specs
 * ========================================================================= */
static const struct device *const i2c_bus     = DEVICE_DT_GET(DT_NODELABEL(i2c20));
static const struct device *const npm_mfd     = DEVICE_DT_GET(DT_NODELABEL(npm1300));
static const struct device *const npm_chg     = DEVICE_DT_GET(DT_NODELABEL(npm1300_charger));
static const struct device *const npm_buck2   = DEVICE_DT_GET(DT_NODELABEL(npm1300_buck2));
static const struct device *const sht41_dev   = DEVICE_DT_GET(DT_NODELABEL(sht41));
static const struct device *const bmi270_dev  = DEVICE_DT_GET(DT_NODELABEL(bmi270));
static const struct device *const flash_dev   = DEVICE_DT_GET(DT_NODELABEL(w25q512jv));
static const struct device *const die_temp    = DEVICE_DT_GET(DT_NODELABEL(temp));

static const struct spi_dt_spec stm32_spi = SPI_DT_SPEC_GET(
	DT_NODELABEL(stm32_bridge),
	SPI_OP_MODE_MASTER | SPI_WORD_SET(8) | SPI_TRANSFER_MSB);

static const struct pwm_dt_spec buzzer_pwm = PWM_DT_SPEC_GET(DT_NODELABEL(buzzer_pwm));

static const struct gpio_dt_spec btns[4] = {
	GPIO_DT_SPEC_GET(DT_NODELABEL(button1), gpios),
	GPIO_DT_SPEC_GET(DT_NODELABEL(button2), gpios),
	GPIO_DT_SPEC_GET(DT_NODELABEL(button3), gpios),
	GPIO_DT_SPEC_GET(DT_NODELABEL(button4), gpios),
};

static const struct gpio_dt_spec stm32_int_gpio = GPIO_DT_SPEC_GET(USER_NODE, stm32_int_gpios);
static const struct gpio_dt_spec bmi_int_gpio   = GPIO_DT_SPEC_GET(DT_NODELABEL(bmi270), irq_gpios);

/* =========================================================================
 * Self-Test Summary State
 * ========================================================================= */
struct bringup_report {
	bool gpio_ok;
	bool i2c_scan_ok;
	bool npm1300_ok;
	bool sht41_ok;
	bool bmi270_ok;
	bool bmm150_ok;
	bool flash_ok;
	bool stm32_spi_ok;
	bool stm32_int_ok;
	bool lcd_spi_ok;
	bool ble_ok;

	double vbat_v;
	bool vbus_present;
	double temp_c;
	double rh_pct;
	double acc_x, acc_y, acc_z;
	int16_t mag_x, mag_y, mag_z;
	uint8_t flash_jedec[3];
};

static struct bringup_report report;

/* =========================================================================
 * Stage 1: Core Die Temp & Button / SHPHLD GPIO Safety Check
 * ========================================================================= */
static void test_stage1_core_and_gpios(void)
{
	printk("\n[1/9] Core Die Temp & GPIO Safety Check\n");

	if (device_is_ready(die_temp) && sensor_sample_fetch(die_temp) == 0) {
		struct sensor_value tv;

		if (sensor_channel_get(die_temp, SENSOR_CHAN_DIE_TEMP, &tv) == 0) {
			printk("  nRF54L15 Die Temp : %.2f C\n", sensor_value_to_double(&tv));
		}
	}

	bool ok = true;

	for (int i = 0; i < 4; i++) {
		if (!gpio_is_ready_dt(&btns[i]) ||
		    gpio_pin_configure_dt(&btns[i], GPIO_INPUT) != 0) {
			printk("  [FAIL] SW_%d GPIO init failed\n", i + 1);
			ok = false;
			continue;
		}
		int pressed = gpio_pin_get_dt(&btns[i]);

		printk("  SW_%d idle state   : %s\n", i + 1,
		       pressed > 0 ? "PRESSED/SHORTED LOW (!)" : "Released (HIGH via pull-up)");
		if (pressed > 0) {
			printk("  [WARN] SW_%d reads LOW at boot — check button solder bridge if populated\n",
			       i + 1);
		}
	}

	(void)gpio_pin_configure_dt(&stm32_int_gpio, GPIO_INPUT | GPIO_PULL_DOWN);
	report.gpio_ok = ok;
	printk("  Result            : %s\n", ok ? "[PASS]" : "[FAIL]");
}

/* =========================================================================
 * Stage 2: Main I2C Bus Scan (i2c20: SDA=P1.06, SCL=P1.08)
 * ========================================================================= */
static void test_stage2_i2c_scan(void)
{
	printk("\n[2/9] Main I2C20 Bus Scan (P1.06 SDA, P1.08 SCL)\n");
	if (!device_is_ready(i2c_bus)) {
		printk("  [FAIL] i2c20 controller not ready\n");
		return;
	}

	bool seen_44 = false, seen_68 = false, seen_6b = false;

	for (uint8_t addr = 0x08U; addr <= 0x77U; addr++) {
		struct i2c_msg msg = {
			.buf = NULL,
			.len = 0U,
			.flags = I2C_MSG_WRITE | I2C_MSG_STOP,
		};
		if (i2c_transfer(i2c_bus, &msg, 1U, addr) == 0) {
			const char *label = "Unknown device";

			if (addr == 0x44U) {
				label = "U3 Sensirion SHT41-P-NF";
				seen_44 = true;
			} else if (addr == 0x68U) {
				label = "U5 Bosch BMI270 IMU";
				seen_68 = true;
			} else if (addr == 0x6BU) {
				label = "U8 Nordic nPM1300 PMIC";
				seen_6b = true;
			}
			printk("  ACK @ 0x%02X        : %s\n", addr, label);
		}
	}

	report.i2c_scan_ok = seen_44 && seen_68 && seen_6b;
	printk("  Expected 0x44/0x68/0x6B -> %s\n",
	       report.i2c_scan_ok ? "[PASS]" : "[FAIL - missing I2C ACK]");
}

/* =========================================================================
 * Stage 3: U8 nPM1300 PMIC Safety & Power Telemetry (0x6B)
 * ========================================================================= */
#define NPM_BUCK_BASE          0x04U
#define NPM_BUCK_OFFSET_STATUS 0x34U
#define NPM_VBUS_BASE          0x02U
#define NPM_VBUS_OFFSET_STATUS 0x07U

static void test_stage3_npm1300(void)
{
	printk("\n[3/9] U8 nPM1300 PMIC Safety & Telemetry (0x6B)\n");
	if (!device_is_ready(npm_mfd) || !device_is_ready(npm_buck2)) {
		printk("  [FAIL] nPM1300 MFD / BUCK2 device not ready\n");
		return;
	}

	uint8_t buck_stat = 0U, vbus_stat = 0U;
	int r1 = mfd_npm13xx_reg_read(npm_mfd, NPM_BUCK_BASE, NPM_BUCK_OFFSET_STATUS, &buck_stat);
	int r2 = mfd_npm13xx_reg_read(npm_mfd, NPM_VBUS_BASE, NPM_VBUS_OFFSET_STATUS, &vbus_stat);

	if (r1 != 0 || r2 != 0) {
		printk("  [FAIL] Failed reading nPM1300 status registers (%d, %d)\n", r1, r2);
		return;
	}

	bool buck1_on = (buck_stat & BIT(0)) != 0U;
	bool buck2_on = (buck_stat & BIT(4)) != 0U;

	report.vbus_present = (vbus_stat & BIT(0)) != 0U;
	printk("  BUCKSTATUS (0x0434): 0x%02X -> BUCK1=%s (must be OFF), BUCK2(3V0)=%s\n",
	       buck_stat, buck1_on ? "ON [DANGER!]" : "OFF [SAFE]", buck2_on ? "ON [OK]" : "OFF");
	printk("  VBUSINSTATUS      : 0x%02X -> VBUS=%s\n",
	       vbus_stat, report.vbus_present ? "PRESENT" : "ABSENT (Battery-only)");

	if (device_is_ready(npm_chg) && sensor_sample_fetch(npm_chg) == 0) {
		struct sensor_value vbat, ibat, tdie, st;

		if (sensor_channel_get(npm_chg, SENSOR_CHAN_GAUGE_VOLTAGE, &vbat) == 0) {
			report.vbat_v = sensor_value_to_double(&vbat);
		}
		(void)sensor_channel_get(npm_chg, SENSOR_CHAN_GAUGE_AVG_CURRENT, &ibat);
		(void)sensor_channel_get(npm_chg, SENSOR_CHAN_DIE_TEMP, &tdie);
		(void)sensor_channel_get(npm_chg,
			(enum sensor_channel)SENSOR_CHAN_NPM13XX_CHARGER_STATUS, &st);

		printk("  VBAT              : %.3f V %s\n", report.vbat_v,
		       report.vbat_v < 2.0 ? "(No LiPo connected — USB-only mode)" : "(Battery detected)");
		printk("  IBAT              : %.2f mA | PMIC Die Temp: %.1f C | ChgStatus: 0x%02X\n",
		       sensor_value_to_double(&ibat) * 1000.0,
		       sensor_value_to_double(&tdie), st.val1);
	}

	report.npm1300_ok = (!buck1_on) && buck2_on;
	printk("  Result            : %s\n", report.npm1300_ok ? "[PASS]" : "[FAIL]");
}

/* =========================================================================
 * Stage 4: U3 Sensirion SHT41-P-NF Temperature & Humidity (0x44)
 * ========================================================================= */
static void test_stage4_sht41(void)
{
	printk("\n[4/9] U3 Sensirion SHT41-P-NF Sensor (0x44)\n");
	if (!device_is_ready(sht41_dev)) {
		printk("  [FAIL] SHT41 driver not ready\n");
		return;
	}

	/* Read factory 32-bit serial number (command 0x89) */
	uint8_t cmd = 0x89U;
	uint8_t sn[6] = {0};

	if (i2c_write(i2c_bus, &cmd, 1U, 0x44U) == 0) {
		k_msleep(2);
		if (i2c_read(i2c_bus, sn, sizeof(sn), 0x44U) == 0) {
			uint32_t serial = ((uint32_t)sn[0] << 24) | ((uint32_t)sn[1] << 16) |
					  ((uint32_t)sn[3] << 8)  | (uint32_t)sn[4];
			printk("  Serial Number     : 0x%08X\n", serial);
		}
	}

	if (sensor_sample_fetch(sht41_dev) != 0) {
		printk("  [FAIL] SHT41 sample fetch failed\n");
		return;
	}

	struct sensor_value t, h;

	(void)sensor_channel_get(sht41_dev, SENSOR_CHAN_AMBIENT_TEMP, &t);
	(void)sensor_channel_get(sht41_dev, SENSOR_CHAN_HUMIDITY, &h);
	report.temp_c = sensor_value_to_double(&t);
	report.rh_pct = sensor_value_to_double(&h);

	printk("  Ambient           : %.2f C, %.2f %%RH\n", report.temp_c, report.rh_pct);
	report.sht41_ok = (report.temp_c > -20.0 && report.temp_c < 75.0 &&
			   report.rh_pct >= 0.0 && report.rh_pct <= 100.0);
	printk("  Result            : %s\n", report.sht41_ok ? "[PASS]" : "[FAIL]");
}

/* =========================================================================
 * Stage 5: U5 Bosch BMI270 6-Axis IMU (0x68, INT1=P1.05)
 * ========================================================================= */
static void test_stage5_bmi270(void)
{
	printk("\n[5/9] U5 Bosch BMI270 6-Axis IMU (0x68, INT1=P1.05)\n");
	if (!device_is_ready(bmi270_dev)) {
		printk("  [FAIL] BMI270 driver not ready (config blob load or CHIP_ID failed)\n");
		return;
	}

	uint8_t chip_id = 0U;

	(void)i2c_reg_read_byte(i2c_bus, 0x68U, 0x00U, &chip_id);
	printk("  CHIP_ID (0x00)    : 0x%02X (expected 0x24)\n", chip_id);

	struct sensor_value full_scale, odr, oversampling;

	/* Configure 4G Accel @ 100 Hz & 1000 dps Gyro @ 100 Hz */
	full_scale.val1 = 4;
	full_scale.val2 = 0;
	odr.val1 = 100;
	odr.val2 = 0;
	oversampling.val1 = 1;
	oversampling.val2 = 0;

	(void)sensor_attr_set(bmi270_dev, SENSOR_CHAN_ACCEL_XYZ, SENSOR_ATTR_FULL_SCALE, &full_scale);
	(void)sensor_attr_set(bmi270_dev, SENSOR_CHAN_ACCEL_XYZ, SENSOR_ATTR_OVERSAMPLING, &oversampling);
	(void)sensor_attr_set(bmi270_dev, SENSOR_CHAN_ACCEL_XYZ, SENSOR_ATTR_SAMPLING_FREQUENCY, &odr);

	full_scale.val1 = 1000;
	(void)sensor_attr_set(bmi270_dev, SENSOR_CHAN_GYRO_XYZ, SENSOR_ATTR_FULL_SCALE, &full_scale);
	(void)sensor_attr_set(bmi270_dev, SENSOR_CHAN_GYRO_XYZ, SENSOR_ATTR_OVERSAMPLING, &oversampling);
	(void)sensor_attr_set(bmi270_dev, SENSOR_CHAN_GYRO_XYZ, SENSOR_ATTR_SAMPLING_FREQUENCY, &odr);

	k_msleep(30);

	if (sensor_sample_fetch(bmi270_dev) != 0) {
		printk("  [FAIL] BMI270 sample fetch failed\n");
		return;
	}

	struct sensor_value acc[3], gyr[3];

	(void)sensor_channel_get(bmi270_dev, SENSOR_CHAN_ACCEL_XYZ, acc);
	(void)sensor_channel_get(bmi270_dev, SENSOR_CHAN_GYRO_XYZ, gyr);

	report.acc_x = sensor_value_to_double(&acc[0]);
	report.acc_y = sensor_value_to_double(&acc[1]);
	report.acc_z = sensor_value_to_double(&acc[2]);
	double norm = sqrt(report.acc_x * report.acc_x +
			   report.acc_y * report.acc_y +
			   report.acc_z * report.acc_z);

	printk("  Accel (m/s^2)     : X=%.2f, Y=%.2f, Z=%.2f (|g|=%.2f)\n",
	       report.acc_x, report.acc_y, report.acc_z, norm);
	printk("  Gyro  (rad/s)     : X=%.3f, Y=%.3f, Z=%.3f\n",
	       sensor_value_to_double(&gyr[0]),
	       sensor_value_to_double(&gyr[1]),
	       sensor_value_to_double(&gyr[2]));

	if (gpio_is_ready_dt(&bmi_int_gpio)) {
		(void)gpio_pin_configure_dt(&bmi_int_gpio, GPIO_INPUT);
		printk("  INT1 (P1.05) pin  : %d\n", gpio_pin_get_dt(&bmi_int_gpio));
	}

	report.bmi270_ok = (chip_id == 0x24U) && (norm > 4.0 && norm < 16.0);
	printk("  Result            : %s\n", report.bmi270_ok ? "[PASS]" : "[FAIL]");
}

/* =========================================================================
 * Stage 6: U9 Bosch BMM150 Magnetometer (0x12 via BMI270 Aux I2C ASDx/ASCx)
 * ========================================================================= */
#define BMM150_I2C_ADDR 0x12U /* CSB=3V0 (1), SDO=GND (0) -> 0x10 | 0x02 = 0x12 */

static int bmi270_aux_write_reg(uint8_t reg, uint8_t val)
{
	int ret = i2c_reg_write_byte(i2c_bus, 0x68U, 0x4FU, val); /* AUX_WR_DATA */

	if (ret != 0) {
		return ret;
	}
	ret = i2c_reg_write_byte(i2c_bus, 0x68U, 0x4EU, reg);     /* AUX_WR_ADDR */
	if (ret != 0) {
		return ret;
	}
	k_msleep(5);
	return 0;
}

static int bmi270_aux_read_bytes(uint8_t reg, uint8_t *dst, size_t len)
{
	/* man_rd_burst: 0=1B, 1=2B, 2=6B, 3=8B */
	uint8_t burst = (len == 1U) ? 0x00U : 0x03U;
	int ret = i2c_reg_write_byte(i2c_bus, 0x68U, 0x4CU, (uint8_t)(0x80U | burst));

	if (ret != 0) {
		return ret;
	}
	ret = i2c_reg_write_byte(i2c_bus, 0x68U, 0x4DU, reg); /* AUX_RD_ADDR */
	if (ret != 0) {
		return ret;
	}
	k_msleep(5);
	return i2c_burst_read(i2c_bus, 0x68U, 0x04U, dst, len); /* DATA_0..7 */
}

static void test_stage6_bmm150_aux(void)
{
	printk("\n[6/9] U9 Bosch BMM150 Magnetometer (0x12 on BMI270 Aux I2C)\n");
	if (!report.bmi270_ok) {
		printk("  [SKIP] Requires BMI270 ready\n");
		return;
	}

	uint8_t pwr_conf_orig = 0U, pwr_ctrl_orig = 0U, if_conf_orig = 0U;

	(void)i2c_reg_read_byte(i2c_bus, 0x68U, 0x7CU, &pwr_conf_orig);
	(void)i2c_reg_read_byte(i2c_bus, 0x68U, 0x7DU, &pwr_ctrl_orig);
	(void)i2c_reg_read_byte(i2c_bus, 0x68U, 0x6BU, &if_conf_orig);

	/* Disable adv_power_save during Aux setup, enable Aux I2C master (external 4.7k R13/R14) */
	(void)i2c_reg_write_byte(i2c_bus, 0x68U, 0x7CU, pwr_conf_orig & ~BIT(0));
	k_busy_wait(500U);
	(void)i2c_reg_write_byte(i2c_bus, 0x68U, 0x68U, 0x00U); /* AUX_IF_TRIM: internal PU off */
	(void)i2c_reg_write_byte(i2c_bus, 0x68U, 0x6BU, if_conf_orig | BIT(5));  /* IF_CONF.aux */
	(void)i2c_reg_write_byte(i2c_bus, 0x68U, 0x7DU, pwr_ctrl_orig | BIT(0)); /* PWR_CTRL.aux */
	(void)i2c_reg_write_byte(i2c_bus, 0x68U, 0x4BU, (uint8_t)(BMM150_I2C_ADDR << 1));
	(void)i2c_reg_write_byte(i2c_bus, 0x68U, 0x4CU, 0x80U); /* AUX_IF_CONF: manual mode */
	k_msleep(5);

	/* Wake BMM150 from Suspend -> Sleep (Reg 0x4B bit 0 = 1); required before CHIP_ID works! */
	(void)bmi270_aux_write_reg(0x4BU, 0x01U);
	k_msleep(5);

	uint8_t bmm_id = 0U;

	(void)bmi270_aux_read_bytes(0x40U, &bmm_id, 1U);
	printk("  BMM150 CHIP_ID    : 0x%02X (expected 0x32)\n", bmm_id);

	if (bmm_id == 0x32U) {
		/* Trigger single Forced Mode measurement (Reg 0x4C Opmode = 01b -> 0x02) */
		(void)bmi270_aux_write_reg(0x4CU, 0x02U);
		k_msleep(15);

		uint8_t raw[8] = {0};

		if (bmi270_aux_read_bytes(0x42U, raw, sizeof(raw)) == 0) {
			/* BMM150 X/Y are 13-bit 2's complement, Z is 15-bit 2's complement */
			report.mag_x = (int16_t)(((int16_t)(int8_t)raw[1] << 5) | (raw[0] >> 3));
			report.mag_y = (int16_t)(((int16_t)(int8_t)raw[3] << 5) | (raw[2] >> 3));
			report.mag_z = (int16_t)(((int16_t)(int8_t)raw[5] << 7) | (raw[4] >> 1));
			printk("  Raw Mag Counts    : X=%d, Y=%d, Z=%d\n",
			       report.mag_x, report.mag_y, report.mag_z);
		}
		report.bmm150_ok = true;
	}

	/* Restore BMI270 power config */
	(void)i2c_reg_write_byte(i2c_bus, 0x68U, 0x7CU, pwr_conf_orig);
	printk("  Result            : %s\n", report.bmm150_ok ? "[PASS]" : "[FAIL]");
}

/* =========================================================================
 * Stage 7: U6 Winbond W25Q512JVEIQ 64 MB NOR Flash (P2.00-P2.05 sQSPI)
 * ========================================================================= */
#define FLASH_SELF_TEST_ADDR 0x03FFF000UL /* Final 4 KB sector of 64 MB Flash */

static void test_stage7_flash(void)
{
	printk("\n[7/9] U6 Winbond W25Q512JVEIQ 64 MB NOR Flash (P2.00-P2.05)\n");
	if (!device_is_ready(flash_dev)) {
		printk("  [FAIL] w25q512jv MSPI device not ready\n");
		return;
	}

	if (flash_read_jedec_id(flash_dev, report.flash_jedec) != 0) {
		printk("  [FAIL] flash_read_jedec_id failed\n");
		return;
	}
	printk("  JEDEC ID          : %02X %02X %02X (expected EF 40 20 or EF 70 20)\n",
	       report.flash_jedec[0], report.flash_jedec[1], report.flash_jedec[2]);

	uint8_t sfdp[8] = {0};

	if (flash_sfdp_read(flash_dev, 0U, sfdp, sizeof(sfdp)) == 0) {
		printk("  SFDP Header       : '%c%c%c%c' rev %u.%u\n",
		       sfdp[0], sfdp[1], sfdp[2], sfdp[3], sfdp[5], sfdp[4]);
	}

	/* Non-destructive 64-byte Erase + Write + Readback test in final 4 KB sector */
	uint8_t tx_pat[64], rx_pat[64];

	for (size_t i = 0U; i < sizeof(tx_pat); i++) {
		tx_pat[i] = (uint8_t)(0xA5U ^ (i * 7U));
	}
	memset(rx_pat, 0, sizeof(rx_pat));

	int rc = flash_erase(flash_dev, FLASH_SELF_TEST_ADDR, 4096U);

	if (rc == 0) {
		rc = flash_write(flash_dev, FLASH_SELF_TEST_ADDR, tx_pat, sizeof(tx_pat));
	}
	if (rc == 0) {
		rc = flash_read(flash_dev, FLASH_SELF_TEST_ADDR, rx_pat, sizeof(rx_pat));
	}

	bool verify_ok = (rc == 0) && (memcmp(tx_pat, rx_pat, sizeof(tx_pat)) == 0);

	printk("  4KB Sector R/W/V  : %s (@ 0x%08lX)\n",
	       verify_ok ? "64/64 bytes verified OK" : "MISMATCH / ERROR",
	       (unsigned long)FLASH_SELF_TEST_ADDR);

	report.flash_ok = (report.flash_jedec[0] == 0xEFU &&
			   report.flash_jedec[2] == 0x20U &&
			   verify_ok);
	printk("  Result            : %s\n", report.flash_ok ? "[PASS]" : "[FAIL]");
}

/* =========================================================================
 * Stage 8: Inter-MCU SPI_A (SPIM21) + STM32_INT (P1.15 <- PB7) Link Check
 * ========================================================================= */
static void test_stage8_stm32_link(void)
{
	printk("\n[8/9] Inter-MCU SPI_A (P1.10/11/12/14) & STM32_INT (P1.15)\n");
	if (!spi_is_ready_dt(&stm32_spi)) {
		printk("  [FAIL] spi21 controller not ready\n");
		return;
	}

	/* Frame 1: Query STM32 status & request PB7 -> P1.15 interrupt pulse */
	uint8_t tx[4] = { 0xA5U, 'I', 'N', 'T' };
	uint8_t rx[4] = { 0 };
	const struct spi_buf tx_b = { .buf = tx, .len = sizeof(tx) };
	const struct spi_buf rx_b = { .buf = rx, .len = sizeof(rx) };
	const struct spi_buf_set tx_set = { .buffers = &tx_b, .count = 1U };
	const struct spi_buf_set rx_set = { .buffers = &rx_b, .count = 1U };

	int int_before = gpio_pin_get_dt(&stm32_int_gpio);
	int rc = spi_transceive_dt(&stm32_spi, &tx_set, &rx_set);

	printk("  SPI_A RX Bytes    : [%02X %02X %02X %02X] (expected [5A 53 54 xx])\n",
	       rx[0], rx[1], rx[2], rx[3]);

	if (rc == 0 && rx[0] == 0x5AU && rx[1] == 'S' && rx[2] == 'T') {
		report.stm32_spi_ok = true;
		printk("  STM32 Status Flags: VBUS_3VSAFE=%d, SW_1=%d, USB_CFG=%d, Seq=%u\n",
		       (rx[3] >> 0) & 1U, (rx[3] >> 1) & 1U,
		       (rx[3] >> 2) & 1U, (rx[3] >> 4) & 0x0FU);
	}

	/* Poll P1.15 for up to 30 ms to catch STM32's 12 ms HIGH pulse on PB7 */
	bool saw_high = false;

	for (int i = 0; i < 60; i++) {
		if (gpio_pin_get_dt(&stm32_int_gpio) > 0) {
			saw_high = true;
			break;
		}
		k_busy_wait(500U);
	}
	k_msleep(20);
	int int_after = gpio_pin_get_dt(&stm32_int_gpio);

	report.stm32_int_ok = (int_before == 0) && saw_high && (int_after == 0);
	printk("  STM32_INT (P1.15) : idle=%d -> pulse=%d -> idle=%d (%s)\n",
	       int_before, saw_high ? 1 : 0, int_after,
	       report.stm32_int_ok ? "OK" : "NO PULSE");
	printk("  Result            : %s\n",
	       (report.stm32_spi_ok && report.stm32_int_ok) ? "[PASS]" : "[FAIL]");
}

/* =========================================================================
 * Stage 9: BLE Radio Advertising + Optional Display / RGB LEDs / Buzzer
 * ========================================================================= */
static const struct bt_data ad[] = {
	BT_DATA_BYTES(BT_DATA_FLAGS, (BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR)),
	BT_DATA(BT_DATA_NAME_COMPLETE, CONFIG_BT_DEVICE_NAME, sizeof(CONFIG_BT_DEVICE_NAME) - 1),
};

static void play_buzzer_tone(uint32_t freq_hz, uint32_t duration_ms)
{
	if (!pwm_is_ready_dt(&buzzer_pwm) || freq_hz == 0U) {
		return;
	}
	uint32_t period_ns = 1000000000UL / freq_hz;

	/* 25% duty cycle keeps chime pleasant and peak current gentle */
	(void)pwm_set_dt(&buzzer_pwm, period_ns, period_ns / 4U);
	k_msleep(duration_ms);
	(void)pwm_set_dt(&buzzer_pwm, period_ns, 0U);
}

static void render_lcd_dashboard(uint8_t btn_mask)
{
	if (!report.lcd_spi_ok) {
		return;
	}

	lpm_fb_clear(LPM_BLACK);

	/* Top & bottom 8-color RGB verification bars (22 px wide x 10 px tall each) */
	for (uint8_t c = 0U; c < 8U; c++) {
		lpm_fb_fill_rect(c * 22U, 0U, 22U, 10U, c);
		lpm_fb_fill_rect(c * 22U, 166U, 22U, 10U, (uint8_t)(7U - c));
	}

	lpm_fb_draw_text(10U, 15U, "SMARTWATCH REV13", LPM_CYAN, LPM_BLACK, 1U);

	struct {
		const char *name;
		bool ok;
	} rows[] = {
		{ "NPM1300 3V0", report.npm1300_ok },
		{ "SHT41   ENV", report.sht41_ok },
		{ "BMI270  IMU", report.bmi270_ok },
		{ "BMM150  MAG", report.bmm150_ok },
		{ "W25Q512 64M", report.flash_ok },
		{ "STM32   SPI", report.stm32_spi_ok && report.stm32_int_ok },
		{ "BLE   RADIO", report.ble_ok },
	};

	for (size_t i = 0U; i < ARRAY_SIZE(rows); i++) {
		uint16_t y = (uint16_t)(30U + i * 14U);

		lpm_fb_draw_text(8U, y, rows[i].name, LPM_WHITE, LPM_BLACK, 1U);
		lpm_fb_draw_text(116U, y, rows[i].ok ? "PASS" : "FAIL",
				 rows[i].ok ? LPM_GREEN : LPM_RED, LPM_BLACK, 1U);
	}

	char line1[28], line2[28];

	snprintf(line1, sizeof(line1), "T:%d.%dC RH:%d%% V:%d.%dV",
		 (int)report.temp_c, abs((int)(report.temp_c * 10.0)) % 10,
		 (int)report.rh_pct,
		 (int)report.vbat_v, abs((int)(report.vbat_v * 10.0)) % 10);
	snprintf(line2, sizeof(line2), "BTN: %c %c %c %c",
		 (btn_mask & BIT(0)) ? '1' : '-',
		 (btn_mask & BIT(1)) ? '2' : '-',
		 (btn_mask & BIT(2)) ? '3' : '-',
		 (btn_mask & BIT(3)) ? '4' : '-');

	lpm_fb_draw_text(8U, 134U, line1, LPM_YELLOW, LPM_BLACK, 1U);
	lpm_fb_draw_text(8U, 148U, line2, LPM_MAGENTA, LPM_BLACK, 1U);

	(void)lpm013m126a_flush_fb();
}

static void test_stage9_radio_and_ui_peripherals(bool all_core_ok)
{
	printk("\n[9/9] BLE 5.4/6.0 Radio + Display / WS2812B LEDs / Buzzer\n");

	/* 1. BLE Radio & HFXO/LFXO verification */
	int err = bt_enable(NULL);

	if (err == 0) {
		err = bt_le_adv_start(BT_LE_ADV_CONN_FAST_1, ad, ARRAY_SIZE(ad), NULL, 0);
	}
	report.ble_ok = (err == 0);
	printk("  BLE Advertising   : %s (Name: \"%s\")\n",
	       report.ble_ok ? "[PASS]" : "[FAIL]", CONFIG_BT_DEVICE_NAME);

	/* 2. JDI LPM013M126A Display (write-only SPI on FPC1; safe even if LCD not plugged in) */
	report.lcd_spi_ok = (lpm013m126a_init() == 0);
	render_lcd_dashboard(0U);
	printk("  LPM013M126A SPI_B : %s (8-color dashboard pushed if FPC1 populated)\n",
	       report.lcd_spi_ok ? "[OK]" : "[ERR]");

	/* 3. WS2812B RGB LEDs on switched 3V0_PERIPH_SECONDARY (nPM1300 LDO2 + P2.07) */
	if (ws2812_rev13_init() == 0) {
		(void)ws2812_rev13_set_both(20, 0, 0, 20, 0, 0);
		k_msleep(180);
		(void)ws2812_rev13_set_both(0, 20, 0, 0, 20, 0);
		k_msleep(180);
		(void)ws2812_rev13_set_both(0, 0, 20, 0, 0, 20);
		k_msleep(180);

		if (all_core_ok && report.ble_ok) {
			/* Solid dim green = all board ICs passed */
			(void)ws2812_rev13_set_both(0, 12, 0, 0, 12, 0);
		} else {
			/* Solid dim amber = check RTT report */
			(void)ws2812_rev13_set_both(16, 8, 0, 16, 8, 0);
		}
		printk("  WS2812B (LDO2+P2.7): Cycled R->G->B (visible if LED1/LED2 soldered)\n");
	}

	/* 4. Magnetic Buzzer (P1.09 PWM20; safe no-op if U7 not yet soldered) */
	if (all_core_ok && report.ble_ok) {
		play_buzzer_tone(2700U, 45U);
		k_msleep(20);
		play_buzzer_tone(3600U, 55U);
	} else {
		play_buzzer_tone(1200U, 120U);
	}
	printk("  Buzzer (P1.09 PWM): Chirped (audible if U7 soldered), gate now OFF\n");
}

/* =========================================================================
 * Main Entry & Interactive Hardware Monitor Loop
 * ========================================================================= */
int main(void)
{
	/* Brief startup settle so probe-rs RTT attaches cleanly from reset */
	k_msleep(150);

	printk("\n============================================================\n");
	printk("  SmartWatch rev13 Hardware Bring-Up & Self-Test Suite\n");
	printk("  MCU: HJSIP HJ-N54_SIP-L15 (Nordic nRF54L15 @ 128 MHz)\n");
	printk("============================================================\n");

	test_stage1_core_and_gpios();
	test_stage2_i2c_scan();
	test_stage3_npm1300();
	test_stage4_sht41();
	test_stage5_bmi270();
	test_stage6_bmm150_aux();
	test_stage7_flash();
	test_stage8_stm32_link();

	bool all_core_ok = report.gpio_ok && report.i2c_scan_ok && report.npm1300_ok &&
			   report.sht41_ok && report.bmi270_ok && report.bmm150_ok &&
			   report.flash_ok && report.stm32_spi_ok && report.stm32_int_ok;

	test_stage9_radio_and_ui_peripherals(all_core_ok);

	printk("\n============================================================\n");
	printk("  BRING-UP SUMMARY: %s\n",
	       (all_core_ok && report.ble_ok) ? "ALL ON-BOARD SUBSYSTEMS PASSED!"
					      : "CHECK FAILED SUBSYSTEM(S) ABOVE");
	printk("  - GPIO / SHPHLD Pull-up : %s\n", report.gpio_ok ? "PASS" : "FAIL");
	printk("  - I2C20 Bus (44/68/6B)  : %s\n", report.i2c_scan_ok ? "PASS" : "FAIL");
	printk("  - U8 nPM1300 PMIC (3V0) : %s\n", report.npm1300_ok ? "PASS" : "FAIL");
	printk("  - U3 SHT41 Temp/RH      : %s\n", report.sht41_ok ? "PASS" : "FAIL");
	printk("  - U5 BMI270 6-Axis IMU  : %s\n", report.bmi270_ok ? "PASS" : "FAIL");
	printk("  - U9 BMM150 Mag (Aux)   : %s\n", report.bmm150_ok ? "PASS" : "FAIL");
	printk("  - U6 W25Q512 64MB Flash : %s\n", report.flash_ok ? "PASS" : "FAIL");
	printk("  - U2 STM32 SPI_A + INT  : %s\n",
	       (report.stm32_spi_ok && report.stm32_int_ok) ? "PASS" : "FAIL");
	printk("  - U1 BLE 5.4/6.0 Radio  : %s\n", report.ble_ok ? "PASS" : "FAIL");
	printk("============================================================\n");
	printk("Entering live interactive monitor (press SW_1..SW_4 to test)...\n\n");

	uint8_t prev_btns = 0U;
	uint32_t loop_ticks = 0U;

	while (1) {
		uint8_t cur_btns = 0U;

		for (int i = 0; i < 4; i++) {
			if (gpio_pin_get_dt(&btns[i]) > 0) {
				cur_btns |= BIT(i);
			}
		}

		if (cur_btns != prev_btns) {
			for (int i = 0; i < 4; i++) {
				bool now = (cur_btns & BIT(i)) != 0U;
				bool was = (prev_btns & BIT(i)) != 0U;

				if (now != was) {
					printk("[BTN] SW_%d %s\n", i + 1,
					       now ? "PRESSED" : "RELEASED");
					if (now) {
						(void)ws2812_rev13_set_both(0, 0, 24, 24, 0, 24);
						play_buzzer_tone((uint32_t)(2400 + i * 400), 20U);
					} else if (cur_btns == 0U) {
						(void)ws2812_rev13_set_both(0, 10, 0, 0, 10, 0);
					}
				}
			}
			prev_btns = cur_btns;
			render_lcd_dashboard(cur_btns);
		}

		/* Toggle JDI LPM013M126A serial VCOM polarity every 500 ms (1 Hz fCOM) */
		if ((loop_ticks % 25U) == 0U) {
			(void)lpm013m126a_toggle_vcom();
		}

		/* Print live sensor + battery telemetry every 5 seconds */
		if ((loop_ticks % 250U) == 0U && loop_ticks > 0U) {
			if (sensor_sample_fetch(sht41_dev) == 0) {
				struct sensor_value t, h;

				(void)sensor_channel_get(sht41_dev, SENSOR_CHAN_AMBIENT_TEMP, &t);
				(void)sensor_channel_get(sht41_dev, SENSOR_CHAN_HUMIDITY, &h);
				report.temp_c = sensor_value_to_double(&t);
				report.rh_pct = sensor_value_to_double(&h);
			}
			if (sensor_sample_fetch(bmi270_dev) == 0) {
				struct sensor_value acc[3];

				(void)sensor_channel_get(bmi270_dev, SENSOR_CHAN_ACCEL_XYZ, acc);
				report.acc_x = sensor_value_to_double(&acc[0]);
				report.acc_y = sensor_value_to_double(&acc[1]);
				report.acc_z = sensor_value_to_double(&acc[2]);
			}
			if (sensor_sample_fetch(npm_chg) == 0) {
				struct sensor_value vbat;

				if (sensor_channel_get(npm_chg, SENSOR_CHAN_GAUGE_VOLTAGE, &vbat) == 0) {
					report.vbat_v = sensor_value_to_double(&vbat);
				}
			}
			printk("[LIVE] VBAT=%.3fV | %.2fC %.1f%%RH | Acc=(%.2f, %.2f, %.2f) m/s^2\n",
			       report.vbat_v, report.temp_c, report.rh_pct,
			       report.acc_x, report.acc_y, report.acc_z);
		}

		loop_ticks++;
		k_msleep(20);
	}

	return 0;
}
