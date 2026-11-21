/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * SmartWatch rev13 Hardware Bring-Up, Self-Test & Interactive RTT Console
 * Target: U1 (HJSIP HJ-N54_SIP-L15 / Nordic nRF54L15 @ 128 MHz)
 *
 * Streams structured diagnostics over SEGGER RTT (`probe-rs run` / `probe-rs attach`),
 * accepts interactive terminal commands on RTT Down Channel 0 (type `help` + Enter),
 * renders a live 8-color status dashboard on the JDI LPM013M126A display (if connected),
 * exercises the WS2812B RGB LEDs (thermal-clamped + LDO2 powered OFF when idle = 0 mW),
 * chirps the buzzer, advertises over BLE ("SW-rev13"), and monitors buttons/sensors.
 */

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SEGGER_RTT.h>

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
#include <zephyr/sys/reboot.h>
#include <zephyr/sys/util.h>

#include "cube_demo.h"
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
	double ibat_ma;
	bool vbus_present;
	bool shphld_high;
	double temp_c;
	double rh_pct;
	double acc_x, acc_y, acc_z;
	double gyr_x, gyr_y, gyr_z;
	int16_t mag_x, mag_y, mag_z;
	uint8_t flash_jedec[3];
};

static struct bringup_report report;
static bool bt_started;
static bool bmi270_configured;
static bool live_stream_enabled;
static bool lcd_light_theme = true; /* High-contrast Paper-White MIP default */
static uint32_t backlight_ticks_rem; /* >0 while temporary 50 Hz transmissive backlight is on */

/* =========================================================================
 * nPM1300 Register Constants (nPM1300 PS v1.3)
 * ========================================================================= */
#define NPM_VBUS_BASE          0x02U
#define NPM_VBUS_OFFSET_STATUS 0x07U

#define NPM_BUCK_BASE          0x04U
#define NPM_BUCK_OFFSET_STATUS 0x34U
#define NPM_BUCK1_PWRGOOD_MASK 0x04U /* Bit 2: BUCK1PWRGOOD */
#define NPM_BUCK2_PWRGOOD_MASK 0x40U /* Bit 6: BUCK2PWRGOOD */

#define NPM_LDSW_BASE          0x08U
#define NPM_LDSW_OFFSET_STATUS 0x04U
#define NPM_LDSW1_ON_MASK      0x03U /* Bits [1:0]: LDSW1/LDO1 */
#define NPM_LDSW2_ON_MASK      0x0CU /* Bits [3:2]: LDSW2/LDO2 */

#define NPM_SHIP_BASE          0x0BU
#define NPM_SHIP_OFFSET_STATUS 0x05U /* Bit 0: SHPHLDPINSTATUS (0=LOW, 1=HIGH) */

static uint8_t read_buttons_mask(void)
{
	uint8_t mask = 0U;

	for (int i = 0; i < 4; i++) {
		if (gpio_pin_get_dt(&btns[i]) > 0) {
			mask |= BIT(i);
		}
	}
	return mask;
}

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
			printk("  [WARN] SW_%d reads LOW — inspect SW%d center pad vs GND pads\n",
			       i + 1, i == 0 ? 1 : (i == 1 ? 10 : (i == 2 ? 8 : 9)));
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
static void test_stage3_npm1300(void)
{
	printk("\n[3/9] U8 nPM1300 PMIC Safety & Telemetry (0x6B)\n");
	if (!device_is_ready(npm_mfd) || !device_is_ready(npm_buck2)) {
		printk("  [FAIL] nPM1300 MFD / BUCK2 device not ready\n");
		return;
	}

	uint8_t buck_stat = 0U, ldsw_stat = 0U, vbus_stat = 0U, shphld_stat = 0U;
	int r1 = mfd_npm13xx_reg_read(npm_mfd, NPM_BUCK_BASE, NPM_BUCK_OFFSET_STATUS, &buck_stat);
	int r2 = mfd_npm13xx_reg_read(npm_mfd, NPM_LDSW_BASE, NPM_LDSW_OFFSET_STATUS, &ldsw_stat);
	int r3 = mfd_npm13xx_reg_read(npm_mfd, NPM_VBUS_BASE, NPM_VBUS_OFFSET_STATUS, &vbus_stat);
	int r4 = mfd_npm13xx_reg_read(npm_mfd, NPM_SHIP_BASE, NPM_SHIP_OFFSET_STATUS, &shphld_stat);

	if (r1 != 0 || r2 != 0 || r3 != 0 || r4 != 0) {
		printk("  [FAIL] Failed reading nPM1300 status registers (%d,%d,%d,%d)\n",
		       r1, r2, r3, r4);
		return;
	}

	bool buck1_on = (buck_stat & NPM_BUCK1_PWRGOOD_MASK) != 0U;
	bool buck2_on = (buck_stat & NPM_BUCK2_PWRGOOD_MASK) != 0U;
	bool ldsw1_on = (ldsw_stat & NPM_LDSW1_ON_MASK) != 0U;
	bool ldsw2_on = (ldsw_stat & NPM_LDSW2_ON_MASK) != 0U;

	report.vbus_present = (vbus_stat & BIT(0)) != 0U;
	report.shphld_high = (shphld_stat & BIT(0)) != 0U;

	printk("  BUCKSTATUS (0x0434): 0x%02X -> BUCK1=%s (must be OFF), BUCK2(3V0)=%s\n",
	       buck_stat, buck1_on ? "ON [DANGER!]" : "OFF [SAFE]", buck2_on ? "ON [OK]" : "OFF");
	printk("  LDSWSTATUS (0x0804): 0x%02X -> LDO1=%s (must be OFF), LDO2(LED)=%s\n",
	       ldsw_stat, ldsw1_on ? "ON [DANGER!]" : "OFF [SAFE]",
	       ldsw2_on ? "ON" : "OFF (0 mW idle)");
	printk("  VBUS / SHPHLD     : VBUS=%s (0x%02X) | SHPHLD pin=%s\n",
	       report.vbus_present ? "PRESENT" : "ABSENT", vbus_stat,
	       report.shphld_high ? "HIGH (idle OK)" : "LOW (held/pulled down)");

	if (device_is_ready(npm_chg) && sensor_sample_fetch(npm_chg) == 0) {
		struct sensor_value vbat, ibat, tdie, st;

		if (sensor_channel_get(npm_chg, SENSOR_CHAN_GAUGE_VOLTAGE, &vbat) == 0) {
			report.vbat_v = sensor_value_to_double(&vbat);
		}
		if (sensor_channel_get(npm_chg, SENSOR_CHAN_GAUGE_AVG_CURRENT, &ibat) == 0) {
			report.ibat_ma = sensor_value_to_double(&ibat) * 1000.0;
		}
		(void)sensor_channel_get(npm_chg, SENSOR_CHAN_DIE_TEMP, &tdie);
		(void)sensor_channel_get(npm_chg,
			(enum sensor_channel)SENSOR_CHAN_NPM13XX_CHARGER_STATUS, &st);

		const char *vbat_note = "(LiPo active)";

		if (report.vbus_present && fabs(report.ibat_ma) < 1.5 && report.vbat_v > 4.15) {
			vbat_note = "(Full LiPo OR open CN1 cap floating at 4.20V VTERM)";
		} else if (report.vbat_v < 2.0) {
			vbat_note = "(No LiPo connected)";
		}

		printk("  VBAT              : %.3f V %s\n", report.vbat_v, vbat_note);
		printk("  IBAT              : %.2f mA | PMIC Die Temp: %.1f C | ChgStatus: 0x%02X\n",
		       report.ibat_ma, sensor_value_to_double(&tdie), st.val1);
	}

	report.npm1300_ok = (!buck1_on) && (!ldsw1_on) && buck2_on;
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

	if (!bmi270_configured) {
		struct sensor_value full_scale, odr, oversampling;

		/* Configure 4G Accel @ 100 Hz & 1000 dps Gyro @ 100 Hz */
		full_scale.val1 = 4;
		full_scale.val2 = 0;
		odr.val1 = 100;
		odr.val2 = 0;
		oversampling.val1 = 1;
		oversampling.val2 = 0;

		(void)sensor_attr_set(bmi270_dev, SENSOR_CHAN_ACCEL_XYZ,
				      SENSOR_ATTR_FULL_SCALE, &full_scale);
		(void)sensor_attr_set(bmi270_dev, SENSOR_CHAN_ACCEL_XYZ,
				      SENSOR_ATTR_OVERSAMPLING, &oversampling);
		(void)sensor_attr_set(bmi270_dev, SENSOR_CHAN_ACCEL_XYZ,
				      SENSOR_ATTR_SAMPLING_FREQUENCY, &odr);

		full_scale.val1 = 1000;
		(void)sensor_attr_set(bmi270_dev, SENSOR_CHAN_GYRO_XYZ,
				      SENSOR_ATTR_FULL_SCALE, &full_scale);
		(void)sensor_attr_set(bmi270_dev, SENSOR_CHAN_GYRO_XYZ,
				      SENSOR_ATTR_OVERSAMPLING, &oversampling);
		(void)sensor_attr_set(bmi270_dev, SENSOR_CHAN_GYRO_XYZ,
				      SENSOR_ATTR_SAMPLING_FREQUENCY, &odr);

		/* BMI270 normal-mode gyro + accel startup & filter settle (~80 ms) */
		k_msleep(100);
		bmi270_configured = true;
	}

	double norm = 0.0;

	for (int attempt = 0; attempt < 4; attempt++) {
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
		report.gyr_x = sensor_value_to_double(&gyr[0]);
		report.gyr_y = sensor_value_to_double(&gyr[1]);
		report.gyr_z = sensor_value_to_double(&gyr[2]);

		norm = sqrt(report.acc_x * report.acc_x +
			    report.acc_y * report.acc_y +
			    report.acc_z * report.acc_z);
		if (norm > 2.0) {
			break;
		}
		k_msleep(30);
	}

	printk("  Accel (m/s^2)     : X=%.2f, Y=%.2f, Z=%.2f (|g|=%.2f)\n",
	       report.acc_x, report.acc_y, report.acc_z, norm);
	printk("  Gyro  (rad/s)     : X=%.3f, Y=%.3f, Z=%.3f\n",
	       report.gyr_x, report.gyr_y, report.gyr_z);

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
	report.bmm150_ok = false;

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
	report.stm32_spi_ok = false;
	report.stm32_int_ok = false;

	if (!spi_is_ready_dt(&stm32_spi)) {
		printk("  [FAIL] spi21 controller not ready\n");
		return;
	}

	/* Query STM32 status & request PB7 -> P1.15 interrupt pulse */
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
 * Stage 9: BLE Radio Advertising + Display / Cutout-Safe LEDs / Buzzer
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

	/*
	 * Reflective MIP LCDs (JDI LPM013M126A, 26% reflectance, no internal backlight)
	 * achieve maximum brightness & contrast with a Paper-White background (all R+G+B
	 * sub-mirrors open = 100% reflectance) and bold 2x-scale (12x16 px) black text.
	 */
	uint8_t bg = lcd_light_theme ? LPM_WHITE : LPM_BLACK;
	uint8_t fg = lcd_light_theme ? LPM_BLACK : LPM_WHITE;

	lpm_fb_clear(bg);

	/* Top 8-color RGB verification bar (22 px wide x 6 px tall each) */
	for (uint8_t c = 0U; c < 8U; c++) {
		lpm_fb_fill_rect(c * 22U, 0U, 22U, 6U, c);
	}

	/* Bold 2x header (13 chars * 12 px = 156 px) + crisp divider rule */
	lpm_fb_draw_text(10U, 8U, "REV13 BRINGUP", fg, bg, 2U);
	lpm_fb_fill_rect(4U, 26U, 168U, 2U, fg);

	struct {
		const char *name;
		bool ok;
	} rows[] = {
		{ "PMIC 3V0", report.npm1300_ok },
		{ "SHT41 TH", report.sht41_ok },
		{ "BMI270",   report.bmi270_ok },
		{ "BMM150",   report.bmm150_ok },
		{ "NOR 64MB", report.flash_ok },
		{ "STM32",    report.stm32_spi_ok && report.stm32_int_ok },
		{ "BLE 5.4",  report.ble_ok },
	};

	for (size_t i = 0U; i < ARRAY_SIZE(rows); i++) {
		uint16_t y = (uint16_t)(30U + i * 18U);
		uint8_t pill_bg = rows[i].ok ? LPM_GREEN : LPM_RED;
		uint8_t pill_fg = rows[i].ok ? LPM_BLACK : LPM_WHITE;

		lpm_fb_draw_text(6U, y, rows[i].name, fg, bg, 2U);
		lpm_fb_fill_rect(122U, y, 48U, 16U, pill_bg);
		lpm_fb_draw_text(134U, y, rows[i].ok ? "OK" : "NO", pill_fg, pill_bg, 2U);
	}

	/* High-contrast bottom telemetry bar (bold 2x: Temp + Button states) */
	char footer[16];

	snprintf(footer, sizeof(footer), "%2d.%dC B:%c%c%c%c",
		 (int)report.temp_c, abs((int)(report.temp_c * 10.0)) % 10,
		 (btn_mask & BIT(0)) ? '1' : '-',
		 (btn_mask & BIT(1)) ? '2' : '-',
		 (btn_mask & BIT(2)) ? '3' : '-',
		 (btn_mask & BIT(3)) ? '4' : '-');

	lpm_fb_fill_rect(0U, 157U, 176U, 19U, LPM_YELLOW);
	lpm_fb_draw_text(8U, 159U, footer, LPM_BLACK, LPM_YELLOW, 2U);

	(void)lpm013m126a_flush_fb();
}

static void test_stage9_radio_and_ui_peripherals(bool all_core_ok)
{
	printk("\n[9/9] BLE 5.4/6.0 Radio + Display / WS2812B LEDs / Buzzer\n");

	/* 1. BLE Radio & HFXO/LFXO verification (idempotent across re-runs) */
	if (!bt_started) {
		int err = bt_enable(NULL);

		if (err == 0) {
			err = bt_le_adv_start(BT_LE_ADV_CONN_FAST_1, ad, ARRAY_SIZE(ad), NULL, 0);
		}
		report.ble_ok = (err == 0);
		bt_started = report.ble_ok;
	}
	printk("  BLE Advertising   : %s (Name: \"%s\")\n",
	       report.ble_ok ? "[PASS]" : "[FAIL]", CONFIG_BT_DEVICE_NAME);

	/* 2. JDI LPM013M126A Display (write-only SPI on FPC1; safe even if LCD not plugged in) */
	report.lcd_spi_ok = (lpm013m126a_init() == 0);
	render_lcd_dashboard(read_buttons_mask());
	printk("  LPM013M126A SPI_B : %s (8-color dashboard pushed if FPC1 populated)\n",
	       report.lcd_spi_ok ? "[OK]" : "[ERR]");

	/* 3. Cutout-safe WS2812B: keep strictly OFF by default (0.00 mW); test on demand via `led` */
	if (ws2812_rev13_init() == 0) {
		printk("  WS2812B (LDO2+P2.7): Kept OFF by default (0.00 mW; type 'led' to test)\n");
	}

	/* 4. Magnetic Buzzer (P1.09 PWM20; safe no-op if U7 not yet soldered) */
	if (all_core_ok && report.ble_ok) {
		play_buzzer_tone(2700U, 40U);
		k_msleep(20);
		play_buzzer_tone(3600U, 50U);
	} else {
		play_buzzer_tone(1200U, 100U);
	}
	printk("  Buzzer (P1.09 PWM): Chirped, MOSFET gate now OFF\n");
}

static void run_full_bringup_suite(void)
{
	printk("\n============================================================\n");
	printk("  SmartWatch rev13 Hardware Bring-Up & Self-Test Suite\n");
	printk("  MCU: HJSIP HJ-N54_SIP-L15 (Nordic nRF54L15 @ 128 MHz)\n");
	printk("============================================================\n");

	/* Ensure LEDs & LDO2 start strictly OFF (black + 0V active-discharged) */
	(void)ws2812_rev13_init();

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
}

/* =========================================================================
 * Interactive SEGGER RTT Command Console (RTT Down Channel 0)
 * ========================================================================= */
static void print_help_menu(void)
{
	printk("\nInteractive RTT Commands (type command + Enter in probe-rs):\n");
	printk("  cube / 3d  : Real-time 9-axis 3D Colored Cube (<=60 FPS, white bg, Acc+Mag)\n");
	printk("  t / test   : Re-run full 9-stage verification suite (no reflash!)\n");
	printk("  s / status : Read live PMIC, SHT41, BMI270, buttons & LED rail\n");
	printk("  led        : 2.4s R->G->Split test on BOTH LEDs (LED2=bot, LED1=top)\n");
	printk("  led1 / led2: Test ONLY top LED1 or ONLY bottom LED2 (R->G->B -> OFF)\n");
	printk("  btns       : Read SW_1..SW_4 states + nPM1300 SHPHLD pin status\n");
	printk("  pmic       : Re-run Stage 3 (nPM1300 rails, VBUS, VBAT, IBAT)\n");
	printk("  imu        : Re-run Stages 5 & 6 (BMI270 + BMM150 magnetometer)\n");
	printk("  flash      : Re-run Stage 7 (W25Q512 64MB NOR Flash R/W/V)\n");
	printk("  stm32      : Re-run Stage 8 (SPI_A + STM32_INT pulse)\n");
	printk("  lcd        : Re-init & refresh LPM013M126A display dashboard\n");
	printk("  theme      : Toggle LCD Paper-White (brightest) vs Dark theme\n");
	printk("  bl         : Toggle 20s cool transmissive backlight (50 Hz VCOM)\n");
	printk("  rot        : Cycle LCD rotation +90 deg CW (default 90 deg CW)\n");
	printk("  beep       : Play short 40 ms buzzer test chirp\n");
	printk("  live       : Toggle 5-second [LIVE] sensor stream (%s)\n",
	       live_stream_enabled ? "currently ON" : "currently OFF");
	printk("  reboot     : Cold-reboot nRF54L15\n");
	printk("  h / help   : Show this command list\n");
}

static void cmd_status_snapshot(void)
{
	uint8_t shphld_stat = 0U, vbus_stat = 0U;

	(void)mfd_npm13xx_reg_read(npm_mfd, NPM_SHIP_BASE, NPM_SHIP_OFFSET_STATUS, &shphld_stat);
	(void)mfd_npm13xx_reg_read(npm_mfd, NPM_VBUS_BASE, NPM_VBUS_OFFSET_STATUS, &vbus_stat);

	if (sensor_sample_fetch(sht41_dev) == 0) {
		struct sensor_value t, h;

		(void)sensor_channel_get(sht41_dev, SENSOR_CHAN_AMBIENT_TEMP, &t);
		(void)sensor_channel_get(sht41_dev, SENSOR_CHAN_HUMIDITY, &h);
		report.temp_c = sensor_value_to_double(&t);
		report.rh_pct = sensor_value_to_double(&h);
	}
	if (sensor_sample_fetch(bmi270_dev) == 0) {
		struct sensor_value acc[3], gyr[3];

		(void)sensor_channel_get(bmi270_dev, SENSOR_CHAN_ACCEL_XYZ, acc);
		(void)sensor_channel_get(bmi270_dev, SENSOR_CHAN_GYRO_XYZ, gyr);
		report.acc_x = sensor_value_to_double(&acc[0]);
		report.acc_y = sensor_value_to_double(&acc[1]);
		report.acc_z = sensor_value_to_double(&acc[2]);
		report.gyr_x = sensor_value_to_double(&gyr[0]);
		report.gyr_y = sensor_value_to_double(&gyr[1]);
		report.gyr_z = sensor_value_to_double(&gyr[2]);
	}
	if (sensor_sample_fetch(npm_chg) == 0) {
		struct sensor_value vbat, ibat;

		if (sensor_channel_get(npm_chg, SENSOR_CHAN_GAUGE_VOLTAGE, &vbat) == 0) {
			report.vbat_v = sensor_value_to_double(&vbat);
		}
		if (sensor_channel_get(npm_chg, SENSOR_CHAN_GAUGE_AVG_CURRENT, &ibat) == 0) {
			report.ibat_ma = sensor_value_to_double(&ibat) * 1000.0;
		}
	}

	uint8_t b = read_buttons_mask();

	printk("\n[STATUS]\n");
	printk("  Power  : VBUS=%d | VBAT=%.3f V | IBAT=%.2f mA | LDO2(LED)=%s\n",
	       vbus_stat & 1U, report.vbat_v, report.ibat_ma,
	       ws2812_rev13_is_powered() ? "ON" : "OFF (0 mW)");
	printk("  Env    : %.2f C, %.2f %%RH\n", report.temp_c, report.rh_pct);
	printk("  IMU    : Acc=(%.2f, %.2f, %.2f) m/s^2 | Gyr=(%.3f, %.3f, %.3f) rad/s\n",
	       report.acc_x, report.acc_y, report.acc_z,
	       report.gyr_x, report.gyr_y, report.gyr_z);
	printk("  Buttons: SW_1=%s SW_2=%s SW_3=%s SW_4=%s | nPM1300 SHPHLD=%s\n",
	       (b & BIT(0)) ? "LOW(pressed)" : "HIGH",
	       (b & BIT(1)) ? "LOW(pressed)" : "HIGH",
	       (b & BIT(2)) ? "LOW(pressed)" : "HIGH",
	       (b & BIT(3)) ? "LOW(pressed)" : "HIGH",
	       (shphld_stat & 1U) ? "HIGH" : "LOW");
}

static void cmd_buttons_detail(void)
{
	uint8_t shphld_stat = 0U;

	(void)mfd_npm13xx_reg_read(npm_mfd, NPM_SHIP_BASE, NPM_SHIP_OFFSET_STATUS, &shphld_stat);
	uint8_t b = read_buttons_mask();

	printk("\n[BUTTONS & SHPHLD]\n");
	printk("  SW_1 (P0.04 / SW1 ) : %s\n", (b & BIT(0)) ? "LOW (Pressed/Shorted)" : "HIGH (Idle)");
	printk("  SW_2 (P1.07 / SW10) : %s\n", (b & BIT(1)) ? "LOW (Pressed/Shorted)" : "HIGH (Idle)");
	printk("  SW_3 (P0.00 / SW8 ) : %s\n", (b & BIT(2)) ? "LOW (Pressed/Shorted)" : "HIGH (Idle)");
	printk("  SW_4 (P0.01 / SW9 ) : %s\n", (b & BIT(3)) ? "LOW (Pressed/Shorted)" : "HIGH (Idle)");
	printk("  U8 SHPHLD (0x0B05)  : %s\n", (shphld_stat & 1U) ? "HIGH (1)" : "LOW (0)");
}

static void handle_rtt_command(char *line)
{
	while (*line && isspace((unsigned char)*line)) {
		line++;
	}
	size_t len = strlen(line);

	while (len > 0U && isspace((unsigned char)line[len - 1U])) {
		line[--len] = '\0';
	}
	if (len == 0U) {
		printk("sw13> ");
		return;
	}

	for (size_t i = 0U; i < len; i++) {
		line[i] = (char)tolower((unsigned char)line[i]);
	}

	if (strcmp(line, "h") == 0 || strcmp(line, "help") == 0 || strcmp(line, "?") == 0) {
		print_help_menu();
	} else if (strcmp(line, "cube") == 0 || strcmp(line, "3d") == 0) {
		if (!report.lcd_spi_ok) {
			report.lcd_spi_ok = (lpm013m126a_init() == 0);
		}
		cube_demo_run(i2c_bus, read_buttons_mask);
		render_lcd_dashboard(read_buttons_mask());
	} else if (strcmp(line, "t") == 0 || strcmp(line, "test") == 0) {
		run_full_bringup_suite();
	} else if (strcmp(line, "s") == 0 || strcmp(line, "status") == 0) {
		cmd_status_snapshot();
	} else if (strcmp(line, "led") == 0) {
		printk("Testing BOTH cutout LEDs (<2.5 mW): RED -> GREEN -> (Bot=BLUE, Top=YELLOW)...\n");
		(void)ws2812_rev13_set_both(16, 0, 0, 16, 0, 0);
		k_msleep(800);
		(void)ws2812_rev13_set_both(0, 16, 0, 0, 16, 0);
		k_msleep(800);
		(void)ws2812_rev13_set_both(0, 0, 16, 14, 14, 0);
		k_msleep(800);
		(void)ws2812_rev13_power_off();
		printk("Done — LDO2 disabled (3V0_PERIPH_SECONDARY = 0V, 0.00 mW).\n");
	} else if (strcmp(line, "led1") == 0) {
		printk("Testing TOP LED1 ONLY (LED2=OFF, forwarded via LED2 DO): R -> G -> B...\n");
		(void)ws2812_rev13_set_both(0, 0, 0, 18, 0, 0);
		k_msleep(800);
		(void)ws2812_rev13_set_both(0, 0, 0, 0, 18, 0);
		k_msleep(800);
		(void)ws2812_rev13_set_both(0, 0, 0, 0, 0, 18);
		k_msleep(800);
		(void)ws2812_rev13_power_off();
		printk("Done — LDO2 disabled (0.00 mW).\n");
	} else if (strcmp(line, "led2") == 0) {
		printk("Testing BOTTOM LED2 ONLY (LED1=OFF): R -> G -> B...\n");
		(void)ws2812_rev13_set_both(18, 0, 0, 0, 0, 0);
		k_msleep(800);
		(void)ws2812_rev13_set_both(0, 18, 0, 0, 0, 0);
		k_msleep(800);
		(void)ws2812_rev13_set_both(0, 0, 18, 0, 0, 0);
		k_msleep(800);
		(void)ws2812_rev13_power_off();
		printk("Done — LDO2 disabled (0.00 mW).\n");
	} else if (strcmp(line, "btns") == 0 || strcmp(line, "btn") == 0) {
		cmd_buttons_detail();
	} else if (strcmp(line, "pmic") == 0) {
		test_stage3_npm1300();
	} else if (strcmp(line, "imu") == 0) {
		test_stage5_bmi270();
		test_stage6_bmm150_aux();
	} else if (strcmp(line, "flash") == 0) {
		test_stage7_flash();
	} else if (strcmp(line, "stm32") == 0) {
		test_stage8_stm32_link();
	} else if (strcmp(line, "lcd") == 0) {
		report.lcd_spi_ok = (lpm013m126a_init() == 0);
		render_lcd_dashboard(read_buttons_mask());
		printk("LCD re-initialized & 8-color dashboard pushed (%s, rot=%u deg CW).\n",
		       report.lcd_spi_ok ? "OK" : "ERR", lpm_get_rotation());
	} else if (strcmp(line, "rot") == 0) {
		uint16_t next_rot = (uint16_t)((lpm_get_rotation() + 90U) % 360U);

		lpm_set_rotation(next_rot);
		render_lcd_dashboard(read_buttons_mask());
		printk("LCD rotation set to %u deg CW.\n", next_rot);
	} else if (strcmp(line, "theme") == 0) {
		lcd_light_theme = !lcd_light_theme;
		render_lcd_dashboard(read_buttons_mask());
		printk("LCD theme set to %s.\n",
		       lcd_light_theme ? "PAPER-WHITE (max reflective brightness)" : "DARK");
	} else if (strcmp(line, "bl") == 0) {
		if (backlight_ticks_rem > 0U) {
			backlight_ticks_rem = 0U;
			(void)ws2812_rev13_power_off();
			printk("Backlight OFF (LDO2=0V, VCOM returned to 1 Hz).\n");
		} else {
			/* 20 seconds @ 20 ms/tick = 1000 ticks; 50 Hz VCOM per JDI Note *4-2 */
			backlight_ticks_rem = 1000U;
			(void)ws2812_rev13_set_both(14, 14, 14, 14, 14, 14);
			printk("Backlight ON for 20s (<4 mW white, 50 Hz transmissive VCOM).\n");
		}
	} else if (strcmp(line, "beep") == 0) {
		play_buzzer_tone(3000U, 40U);
		printk("Chirped 3.0 kHz for 40 ms.\n");
	} else if (strcmp(line, "live") == 0) {
		live_stream_enabled = !live_stream_enabled;
		printk("5-second [LIVE] telemetry stream: %s\n",
		       live_stream_enabled ? "ENABLED" : "DISABLED");
	} else if (strcmp(line, "reboot") == 0 || strcmp(line, "reset") == 0) {
		printk("Rebooting nRF54L15...\n");
		(void)ws2812_rev13_power_off();
		k_msleep(50);
		sys_reboot(SYS_REBOOT_COLD);
	} else {
		printk("Unknown command '%s' — type 'help' for available commands.\n", line);
	}

	printk("sw13> ");
}

/* =========================================================================
 * Main Entry & Interactive Hardware Monitor Loop
 * ========================================================================= */
int main(void)
{
	/* Brief startup settle so probe-rs RTT attaches cleanly from reset */
	k_msleep(150);

	run_full_bringup_suite();
	print_help_menu();
	printk("\nsw13> ");

	/* Seed prev_btns to boot state so a held/shorted button doesn't spam at tick 0 */
	uint8_t prev_btns = read_buttons_mask();
	uint32_t loop_ticks = 0U;
	char cmd_buf[64];
	size_t cmd_len = 0U;
	bool prev_was_cr = false;

	while (1) {
		/* 1. Poll SEGGER RTT Down Channel 0 for interactive terminal input */
		char rx_ch[16];
		unsigned int n = SEGGER_RTT_Read(0U, rx_ch, sizeof(rx_ch));

		for (unsigned int i = 0U; i < n; i++) {
			char c = rx_ch[i];

			if (c == '\r') {
				prev_was_cr = true;
				cmd_buf[cmd_len] = '\0';
				cmd_len = 0U;
				handle_rtt_command(cmd_buf);
			} else if (c == '\n') {
				if (!prev_was_cr) {
					cmd_buf[cmd_len] = '\0';
					cmd_len = 0U;
					handle_rtt_command(cmd_buf);
				}
				prev_was_cr = false;
			} else {
				prev_was_cr = false;
				if ((c == '\b' || c == 0x7FU) && cmd_len > 0U) {
					cmd_len--;
				} else if (cmd_len < (sizeof(cmd_buf) - 1U) &&
					   (unsigned char)c >= 0x20U) {
					cmd_buf[cmd_len++] = c;
				}
			}
		}

		/* 2. Monitor button transitions (SW_3/SW_4 enter 3D Cube Mode directly) */
		uint8_t cur_btns = read_buttons_mask();

		if (cur_btns != prev_btns) {
			uint8_t rising = (uint8_t)(cur_btns & ~prev_btns);

			for (int i = 0; i < 4; i++) {
				bool now = (cur_btns & BIT(i)) != 0U;
				bool was = (prev_btns & BIT(i)) != 0U;

				if (now != was) {
					printk("\n[BTN] SW_%d %s\nsw13> ", i + 1,
					       now ? "PRESSED" : "RELEASED");
					if (now) {
						play_buzzer_tone((uint32_t)(2400 + i * 400), 25U);
					}
				}
			}
			prev_btns = cur_btns;
			if ((rising & (BIT(2) | BIT(3))) != 0U) {
				if (!report.lcd_spi_ok) {
					report.lcd_spi_ok = (lpm013m126a_init() == 0);
				}
				cube_demo_run(i2c_bus, read_buttons_mask);
				prev_btns = read_buttons_mask();
				render_lcd_dashboard(prev_btns);
				printk("sw13> ");
			} else {
				render_lcd_dashboard(cur_btns);
			}
		}

		/* 3. JDI LPM013M126A serial VCOM inversion:
		 *    - Reflective mode (backlight OFF): toggle every 500 ms (fCOM = 1 Hz, 2 uW)
		 *    - Transmissive mode (backlight ON): toggle every 20 ms (fCOM = 25 Hz / 50 edges/s
		 *      per JDI Note *4-2 to prevent visible backlight flicker), auto-off after 20 s.
		 */
		if (backlight_ticks_rem > 0U) {
			(void)lpm013m126a_toggle_vcom();
			backlight_ticks_rem--;
			if (backlight_ticks_rem == 0U) {
				(void)ws2812_rev13_power_off();
				printk("\n[BL] 20s auto-off: LDO2 disabled (0.00 mW).\nsw13> ");
			}
		} else if ((loop_ticks % 25U) == 0U) {
			(void)lpm013m126a_toggle_vcom();
		}

		/* 4. Optional 5-second [LIVE] stream (toggled via `live` command) */
		if (live_stream_enabled && (loop_ticks % 250U) == 0U && loop_ticks > 0U) {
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
			printk("\n[LIVE] VBAT=%.3fV | %.2fC %.1f%%RH | Acc=(%.2f, %.2f, %.2f) m/s^2\nsw13> ",
			       report.vbat_v, report.temp_c, report.rh_pct,
			       report.acc_x, report.acc_y, report.acc_z);
		}

		loop_ticks++;
		k_msleep(20);
	}
}
