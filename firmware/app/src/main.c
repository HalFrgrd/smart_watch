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

int main(void)
{
	printk("\n========================================\n");
	printk("  SmartWatch nRF54L15 Devicetree Test   \n");
	printk("========================================\n");

#if DT_NODE_HAS_STATUS(DT_NODELABEL(i2c20), okay)
	printk("[OK] Node i2c20 is configured in Devicetree\n");
#else
	printk("[FAIL] Node i2c20 is missing or disabled\n");
#endif

#if DT_NODE_HAS_STATUS(DT_NODELABEL(spi21), okay)
	printk("[OK] Node spi21 (Inter-MCU) is configured in Devicetree\n");
#else
	printk("[FAIL] Node spi21 is missing or disabled\n");
#endif

#if DT_NODE_HAS_STATUS(DT_NODELABEL(spi00), okay)
	printk("[OK] Node spi00 (Display) is configured in Devicetree\n");
#else
	printk("[FAIL] Node spi00 is missing or disabled\n");
#endif

#if DT_NODE_HAS_STATUS(DT_NODELABEL(sht41), okay)
	printk("[OK] Node sht41 (SHT4x) is configured in Devicetree\n");
#endif

#if DT_NODE_HAS_STATUS(DT_NODELABEL(bmi270), okay)
	printk("[OK] Node bmi270 is configured in Devicetree\n");
#endif

#if DT_NODE_HAS_STATUS(DT_NODELABEL(npm1300), okay)
	printk("[OK] Node npm1300 is configured in Devicetree\n");
#endif

	printk("Devicetree verification complete.\n");
	return 0;
}
