/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 */

#include <sample_usbd.h>

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/usb/usbd.h>
#include <zephyr/usb/bos.h>
#include <zephyr/usb/msos_desc.h>
#include <zephyr/dap/dap_link.h>

#include <zephyr/logging/log.h>
#include <zephyr/drivers/gpio.h>
LOG_MODULE_REGISTER(dap_sample, LOG_LEVEL_INF);

#include "webusb.h"
#include "msosv2.h"

/* Compile-time verification of rev13 STM32L432KBU6 pin assignments in Devicetree */
BUILD_ASSERT(DT_GPIO_PIN(DT_NODELABEL(dp0), clk_gpios) == 1, "NRF_SWDCLK must be on PA1");
BUILD_ASSERT(DT_GPIO_PIN(DT_NODELABEL(dp0), dio_gpios) == 2, "NRF_SWDIO must be on PA2");
BUILD_ASSERT(DT_GPIO_PIN(DT_NODELABEL(dp0), reset_gpios) == 6, "NRF_nRESET must be on PB6");
BUILD_ASSERT(DT_GPIO_PIN(DT_NODELABEL(button1), gpios) == 3, "SW_1 must be on PA3");
BUILD_ASSERT(DT_GPIO_PIN(DT_PATH(zephyr_user), vbus_detect_gpios) == 0, "VBUS_3VSAFE must be on PA0");
BUILD_ASSERT(DT_GPIO_PIN(DT_PATH(zephyr_user), nrf_int_gpios) == 7, "STM32_INT must be on PB7");

DAP_LINK_CONTEXT_DEFINE(sample_dap_ctx, DEVICE_DT_GET_ONE(zephyr_swdp_gpio));

int main(void)
{
	struct usbd_context *sample_usbd;
	int ret;

	ret = dap_link_init(&sample_dap_ctx);
	if (ret) {
		return ret;
	}

	ret = dap_link_backend_usb_init(&sample_dap_ctx);
	if (ret) {
		return ret;
	}

	sample_usbd = sample_usbd_setup_device(NULL);
	if (sample_usbd == NULL) {
		return -ENODEV;
	}

	ret = usbd_add_descriptor(sample_usbd, &bos_vreq_msosv2);
	if (ret) {
		return ret;
	}

	ret = usbd_add_descriptor(sample_usbd, &bos_vreq_webusb);
	if (ret) {
		return ret;
	}

	ret = usbd_init(sample_usbd);
	if (ret) {
		return ret;
	}

	ret = usbd_enable(sample_usbd);
	if (ret) {
		return ret;
	}

	return 0;
}
