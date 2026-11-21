/*
 * Copyright (c) 2016-2019 Intel Corporation
 * Copyright (c) 2023-2026 Nordic Semiconductor ASA / SmartWatch Project
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef SMARTWATCH_MSOSV2_DESCRIPTOR_H_
#define SMARTWATCH_MSOSV2_DESCRIPTOR_H_

#include <zephyr/usb/usbd.h>
#include <zephyr/usb/bos.h>
#include <zephyr/usb/msos_desc.h>

#define SW_MSOS2_VENDOR_CODE	0x02U
#define SW_MSOS2_OS_VERSION	0x0A000000UL

/* CMSIS-DAP v2 WinUSB DeviceInterfaceGUID: {CDB3B5AD-293B-4663-AA36-1AAE46463776} */
#define CMSIS_DAP_V2_DEVICE_INTERFACE_GUID \
	'{', 0x00, 'C', 0x00, 'D', 0x00, 'B', 0x00, '3', 0x00, 'B', 0x00, \
	'5', 0x00, 'A', 0x00, 'D', 0x00, '-', 0x00, '2', 0x00, '9', 0x00, \
	'3', 0x00, 'B', 0x00, '-', 0x00, '4', 0x00, '6', 0x00, '6', 0x00, \
	'3', 0x00, '-', 0x00, 'A', 0x00, 'A', 0x00, '3', 0x00, '6', 0x00, \
	'-', 0x00, '1', 0x00, 'A', 0x00, 'A', 0x00, 'E', 0x00, '4', 0x00, \
	'6', 0x00, '4', 0x00, '6', 0x00, '3', 0x00, '7', 0x00, '7', 0x00, \
	'6', 0x00, '}', 0x00, 0x00, 0x00, 0x00, 0x00

struct sw_msosv2_descriptor {
	struct msosv2_descriptor_set_header header;
	struct msosv2_compatible_id compatible_id;
	struct msosv2_guids_property guids_property;
} __packed;

static const struct sw_msosv2_descriptor sw_msosv2_desc = {
	.header = {
		.wLength = sys_cpu_to_le16(sizeof(struct msosv2_descriptor_set_header)),
		.wDescriptorType = sys_cpu_to_le16(MS_OS_20_SET_HEADER_DESCRIPTOR),
		.dwWindowsVersion = sys_cpu_to_le32(SW_MSOS2_OS_VERSION),
		.wTotalLength = sys_cpu_to_le16(sizeof(struct sw_msosv2_descriptor)),
	},
	.compatible_id = {
		.wLength = sys_cpu_to_le16(sizeof(struct msosv2_compatible_id)),
		.wDescriptorType = sys_cpu_to_le16(MS_OS_20_FEATURE_COMPATIBLE_ID),
		.CompatibleID = {'W', 'I', 'N', 'U', 'S', 'B', 0x00, 0x00},
	},
	.guids_property = {
		.wLength = sys_cpu_to_le16(sizeof(struct msosv2_guids_property)),
		.wDescriptorType = sys_cpu_to_le16(MS_OS_20_FEATURE_REG_PROPERTY),
		.wPropertyDataType = sys_cpu_to_le16(MS_OS_20_PROPERTY_DATA_REG_MULTI_SZ),
		.wPropertyNameLength = sys_cpu_to_le16(42),
		.PropertyName = {DEVICE_INTERFACE_GUIDS_PROPERTY_NAME},
		.wPropertyDataLength = sys_cpu_to_le16(80),
		.bPropertyData = {CMSIS_DAP_V2_DEVICE_INTERFACE_GUID},
	},
};

struct sw_bos_msosv2_descriptor {
	struct usb_bos_platform_descriptor platform;
	struct usb_bos_capability_msos cap;
} __packed;

static const struct sw_bos_msosv2_descriptor sw_bos_msosv2_desc = {
	.platform = {
		.bLength = sizeof(struct usb_bos_platform_descriptor)
			 + sizeof(struct usb_bos_capability_msos),
		.bDescriptorType = USB_DESC_DEVICE_CAPABILITY,
		.bDevCapabilityType = USB_BOS_CAPABILITY_PLATFORM,
		.bReserved = 0,
		.PlatformCapabilityUUID = {
			0xDF, 0x60, 0xDD, 0xD8,
			0x89, 0x45,
			0xC7, 0x4C,
			0x9C, 0xD2,
			0x65, 0x9D, 0x9E, 0x64, 0x8A, 0x9F,
		},
	},
	.cap = {
		.dwWindowsVersion = sys_cpu_to_le32(SW_MSOS2_OS_VERSION),
		.wMSOSDescriptorSetTotalLength = sys_cpu_to_le16(sizeof(sw_msosv2_desc)),
		.bMS_VendorCode = SW_MSOS2_VENDOR_CODE,
		.bAltEnumCode = 0x00,
	},
};

static int sw_msosv2_to_host_cb(const struct usbd_context *const ctx,
				const struct usb_setup_packet *const setup,
				struct net_buf *const buf)
{
	ARG_UNUSED(ctx);
	if (setup->bRequest == SW_MSOS2_VENDOR_CODE &&
	    setup->wIndex == MS_OS_20_DESCRIPTOR_INDEX) {
		net_buf_add_mem(buf, &sw_msosv2_desc,
				MIN(net_buf_tailroom(buf), sizeof(sw_msosv2_desc)));
		return 0;
	}
	return -ENOTSUP;
}

USBD_DESC_BOS_VREQ_DEFINE(bos_vreq_msosv2, sizeof(sw_bos_msosv2_desc), &sw_bos_msosv2_desc,
			  SW_MSOS2_VENDOR_CODE, sw_msosv2_to_host_cb, NULL);

#endif /* SMARTWATCH_MSOSV2_DESCRIPTOR_H_ */
