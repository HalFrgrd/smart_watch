/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Inter-MCU STM32L432 Bridge Manager (P1.15 STM32_INT IRQ + SPI_A Status Query)
 *
 * When USB is plugged in, U2 (STM32L432) wakes from STOP2, cold-boots USB/CMSIS-DAP,
 * and pulses PB7 -> U1 P1.15 (`STM32_INT`) HIGH for 5 ms, immediately waking `power_mgr`
 * to switch the watch into unconstrained `USB_DOCKED` mode!
 */

#include "managers/stm32_mgr.h"
#include "managers/power_mgr.h"

#include <spi_bridge_proto.h>
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/spi.h>
#include <zephyr/sys/printk.h>

#define USER_NODE DT_PATH(zephyr_user)

BUILD_ASSERT(DT_GPIO_PIN(USER_NODE, stm32_int_gpios) == 15, "STM32_INT must be P1.15");
BUILD_ASSERT(DT_GPIO_PIN(DT_NODELABEL(spi21), cs_gpios) == 10, "SPI_A CS must be P1.10");

static const struct gpio_dt_spec stm32_int_gpio = GPIO_DT_SPEC_GET(USER_NODE, stm32_int_gpios);
static const struct spi_dt_spec stm32_spi = SPI_DT_SPEC_GET(
	DT_NODELABEL(stm32_bridge),
	SPI_OP_MODE_MASTER | SPI_WORD_SET(8) | SPI_TRANSFER_MSB);

static struct gpio_callback stm32_int_cb;
static int64_t last_checkpoint_ms = -5000LL;

static void stm32_irq_work_fn(struct k_work *work)
{
	ARG_UNUSED(work);

	uint8_t status = 0U;

	if (stm32_mgr_poll_status(&status) != 0) {
		return;
	}

	if ((status & SPI_BRIDGE_STATUS_PREP_FLASH) != 0U) {
		int64_t now = k_uptime_get();

		if ((now - last_checkpoint_ms) >= 1000LL) {
			last_checkpoint_ms = now;
			power_mgr_checkpoint_state();
			int64_t elapsed_ms = k_uptime_get() - now;

			(void)stm32_mgr_send_ack();
			printk("[STM32] Pre-flash checkpoint saved in %lld ms (time + FG + /lfs) -> ACK sent.\n",
			       (long long)elapsed_ms);
		} else {
			(void)stm32_mgr_send_ack();
		}
	}
}

static K_WORK_DEFINE(stm32_irq_work, stm32_irq_work_fn);

static void stm32_int_isr(const struct device *port, struct gpio_callback *cb, uint32_t pins)
{
	ARG_UNUSED(port);
	ARG_UNUSED(cb);
	ARG_UNUSED(pins);

	/* Enqueue pre-flash SPI_A poll ahead of nPM1300 I2C telemetry work on k_sys_work_q */
	(void)k_work_submit(&stm32_irq_work);
	power_mgr_notify_usb_irq();
}

int stm32_mgr_init(void)
{
	if (!gpio_is_ready_dt(&stm32_int_gpio)) {
		return -ENODEV;
	}

	int ret = gpio_pin_configure_dt(&stm32_int_gpio, GPIO_INPUT | GPIO_PULL_DOWN);

	if (ret != 0) {
		return ret;
	}

	gpio_init_callback(&stm32_int_cb, stm32_int_isr, BIT(stm32_int_gpio.pin));
	(void)gpio_add_callback(stm32_int_gpio.port, &stm32_int_cb);
	(void)gpio_pin_interrupt_configure_dt(&stm32_int_gpio, GPIO_INT_EDGE_RISING);
	return 0;
}

int stm32_mgr_poll_status(uint8_t *out_status_byte)
{
	if (!spi_is_ready_dt(&stm32_spi)) {
		return -ENODEV;
	}

	uint8_t tx[SPI_BRIDGE_FRAME_LEN] = {
		SPI_BRIDGE_CMD_MAGIC0,
		SPI_BRIDGE_CMD_POLL_1,
		SPI_BRIDGE_CMD_POLL_2,
		SPI_BRIDGE_CMD_POLL_3,
	};
	uint8_t rx[SPI_BRIDGE_FRAME_LEN] = { 0 };

	const struct spi_buf tx_buf = { .buf = tx, .len = sizeof(tx) };
	const struct spi_buf rx_buf = { .buf = rx, .len = sizeof(rx) };
	const struct spi_buf_set tx_set = { .buffers = &tx_buf, .count = 1U };
	const struct spi_buf_set rx_set = { .buffers = &rx_buf, .count = 1U };

	int ret = spi_transceive_dt(&stm32_spi, &tx_set, &rx_set);

	if (ret != 0) {
		return ret;
	}
	if (!spi_bridge_rx_is_valid(rx)) {
		return -EAGAIN; /* U2 is asleep in STOP2 on battery (0 uA) */
	}
	if (out_status_byte != NULL) {
		*out_status_byte = rx[3];
	}
	return 0;
}

int stm32_mgr_send_ack(void)
{
	if (!spi_is_ready_dt(&stm32_spi)) {
		return -ENODEV;
	}

	uint8_t tx[SPI_BRIDGE_FRAME_LEN] = {
		SPI_BRIDGE_CMD_MAGIC0,
		SPI_BRIDGE_CMD_ACK_1,
		SPI_BRIDGE_CMD_ACK_2,
		SPI_BRIDGE_CMD_ACK_3,
	};
	uint8_t rx[SPI_BRIDGE_FRAME_LEN] = { 0 };

	const struct spi_buf tx_buf = { .buf = tx, .len = sizeof(tx) };
	const struct spi_buf rx_buf = { .buf = rx, .len = sizeof(rx) };
	const struct spi_buf_set tx_set = { .buffers = &tx_buf, .count = 1U };
	const struct spi_buf_set rx_set = { .buffers = &rx_buf, .count = 1U };

	return spi_transceive_dt(&stm32_spi, &tx_set, &rx_set);
}
