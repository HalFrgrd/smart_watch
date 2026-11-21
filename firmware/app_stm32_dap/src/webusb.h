/*
 * Copyright (c) 2016-2019 Intel Corporation
 * Copyright (c) 2023-2026 Nordic Semiconductor ASA / SmartWatch Project
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef SMARTWATCH_WEBUSB_DESCRIPTOR_H_
#define SMARTWATCH_WEBUSB_DESCRIPTOR_H_

#include <zephyr/usb/usbd.h>
#include <zephyr/usb/bos.h>

#define SW_WEBUSB_REQ_GET_URL		0x02U
#define SW_WEBUSB_DESC_TYPE_URL		0x03U
#define SW_WEBUSB_URL_PREFIX_HTTPS	0x01U
#define SW_WEBUSB_VENDOR_CODE		0x01U
#define SW_WEBUSB_LANDING_PAGE		0x01U

struct sw_usb_bos_webusb_desc {
	struct usb_bos_platform_descriptor platform;
	struct usb_bos_capability_webusb cap;
} __packed;

static const struct sw_usb_bos_webusb_desc sw_bos_cap_webusb = {
	.platform = {
		.bLength = sizeof(struct usb_bos_platform_descriptor)
			 + sizeof(struct usb_bos_capability_webusb),
		.bDescriptorType = USB_DESC_DEVICE_CAPABILITY,
		.bDevCapabilityType = USB_BOS_CAPABILITY_PLATFORM,
		.bReserved = 0,
		.PlatformCapabilityUUID = {
			0x38, 0xB6, 0x08, 0x34,
			0xA9, 0x09,
			0xA0, 0x47,
			0x8B, 0xFD,
			0xA0, 0x76, 0x88, 0x15, 0xB6, 0x65,
		},
	},
	.cap = {
		.bcdVersion = sys_cpu_to_le16(0x0100),
		.bVendorCode = SW_WEBUSB_VENDOR_CODE,
		.iLandingPage = SW_WEBUSB_LANDING_PAGE,
	},
};

static const uint8_t sw_webusb_origin_url[] = {
	0x24, SW_WEBUSB_DESC_TYPE_URL, SW_WEBUSB_URL_PREFIX_HTTPS,
	'w', 'w', 'w', '.',
	'z', 'e', 'p', 'h', 'y', 'r', 'p', 'r', 'o', 'j', 'e', 'c', 't', '.',
	'o', 'r', 'g', '/',
};

static int sw_webusb_to_host_cb(const struct usbd_context *const ctx,
				const struct usb_setup_packet *const setup,
				struct net_buf *const buf)
{
	ARG_UNUSED(ctx);
	if (setup->wIndex == SW_WEBUSB_REQ_GET_URL) {
		uint8_t index = USB_GET_DESCRIPTOR_INDEX(setup->wValue);

		if (index != SW_WEBUSB_LANDING_PAGE) {
			return -ENOTSUP;
		}
		net_buf_add_mem(buf, &sw_webusb_origin_url,
				MIN(net_buf_tailroom(buf), sizeof(sw_webusb_origin_url)));
		return 0;
	}
	return -ENOTSUP;
}

USBD_DESC_BOS_VREQ_DEFINE(bos_vreq_webusb, sizeof(sw_bos_cap_webusb), &sw_bos_cap_webusb,
			  SW_WEBUSB_VENDOR_CODE, sw_webusb_to_host_cb, NULL);

#endif /* SMARTWATCH_WEBUSB_DESCRIPTOR_H_ */
