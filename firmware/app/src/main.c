/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/drivers/spi.h>
#include <zephyr/drivers/sensor.h>
#include <zephyr/drivers/display.h>
#include <zephyr/sys/printk.h>

/* Compile-time verification of rev13 pin assignments in Devicetree */
BUILD_ASSERT(DT_GPIO_PIN(DT_NODELABEL(button1), gpios) == 4, "SW_1 must be on P0.04");
BUILD_ASSERT(DT_GPIO_PIN(DT_NODELABEL(button2), gpios) == 7, "SW_2 must be on P1.07");
BUILD_ASSERT((DT_GPIO_FLAGS(DT_NODELABEL(button2), gpios) & GPIO_PULL_UP) != 0,
	     "SW_2 (P1.07 / SHPHLD) MUST have GPIO_PULL_UP enabled");
BUILD_ASSERT(DT_GPIO_PIN(DT_NODELABEL(button3), gpios) == 0, "SW_3 must be on P0.00");
BUILD_ASSERT(DT_GPIO_PIN(DT_NODELABEL(button4), gpios) == 1, "SW_4 must be on P0.01");
BUILD_ASSERT(DT_GPIO_PIN(DT_NODELABEL(bmi270), irq_gpios) == 5, "BMI270 INT1 must be on P1.05");
BUILD_ASSERT(DT_GPIO_PIN(DT_NODELABEL(spi21), cs_gpios) == 10, "SPI_A CS must be on P1.10");
BUILD_ASSERT(DT_GPIO_PIN(DT_NODELABEL(spi00), cs_gpios) == 10, "SPI_B CS_LCD must be on P2.10");
BUILD_ASSERT(DT_GPIO_PIN(DT_NODELABEL(ls0xx), disp_en_gpios) == 13, "LCD_DISP must be on P1.13");
BUILD_ASSERT(DT_GPIO_PIN(DT_PATH(zephyr_user), stm32_int_gpios) == 15, "STM32_INT must be on P1.15");
BUILD_ASSERT(DT_GPIO_PIN(DT_PATH(zephyr_user), led_data_gpios) == 7, "LED_DATA_IN must be on P2.07");

int main(void)
{
	printk("\n========================================\n");
	printk("  SmartWatch nRF54L15 Devicetree Test   \n");
	printk("========================================\n");

#if DT_NODE_HAS_STATUS(DT_NODELABEL(i2c20), okay)
	printk("[OK] Node i2c20 (Main I2C: SDA=P1.06, SCL=P1.08) is configured\n");
#else
	printk("[FAIL] Node i2c20 is missing or disabled\n");
#endif

#if DT_NODE_HAS_STATUS(DT_NODELABEL(spi21), okay)
	printk("[OK] Node spi21 (Inter-MCU SPI_A: CS=P1.10, MISO=P1.11, CLK=P1.12, MOSI=P1.14) is configured\n");
#else
	printk("[FAIL] Node spi21 is missing or disabled\n");
#endif

#if DT_NODE_HAS_STATUS(DT_NODELABEL(spi00), okay)
	printk("[OK] Node spi00 (Display SPI_B: CLK=P2.06, MOSI=P2.08, CS=P2.10, DISP=P1.13) is configured\n");
#else
	printk("[FAIL] Node spi00 is missing or disabled\n");
#endif

#if DT_NODE_HAS_STATUS(DT_NODELABEL(w25q512jv), okay)
	printk("[OK] Node w25q512jv (64MB QSPI Flash on P2.00-P2.05) is configured\n");
#endif

#if DT_NODE_HAS_STATUS(DT_NODELABEL(sht41), okay)
	printk("[OK] Node sht41 (SHT41-P-NF @ 0x44) is configured\n");
#endif

#if DT_NODE_HAS_STATUS(DT_NODELABEL(bmi270), okay)
	printk("[OK] Node bmi270 (BMI270 @ 0x68, INT1=P1.05, Aux I2C -> BMM150) is configured\n");
#endif

#if DT_NODE_HAS_STATUS(DT_NODELABEL(npm1300), okay)
	printk("[OK] Node npm1300 (nPM1300 @ 0x6B, BUCK2=3V0, LDO2=3V0_PERIPH_SECONDARY) is configured\n");
#endif

#if DT_NODE_HAS_STATUS(DT_NODELABEL(nfct), okay)
	printk("[OK] Node nfct (NFC on P1.02/P1.03) is configured\n");
#endif

	printk("Devicetree verification complete.\n");
	return 0;
}

