/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Reusable Top Status Bar (`y = 0..23`)
 */

#include "ui/status_bar.h"
#include "ui/gfx.h"
#include "ui/fonts.h"
#include "managers/ble_mgr.h"

#include <math.h>
#include <stdio.h>
#include <zephyr/sys/util.h>

void ui_draw_status_bar(const struct watch_ble_msg *ble,
			const struct watch_power_msg *pwr)
{
	/* Clear status bar band to Paper-White + 2px crisp black bottom rule */
	gfx_fill_rect(0U, 0U, LPM_WIDTH, UI_STATUS_BAR_HEIGHT, LPM_WHITE);
	gfx_fill_rect(0U, 22U, LPM_WIDTH, 2U, LPM_BLACK);

	/* 1. Left: BLE Status Pill (`BLE:OFF`, `BLE:ON`, `BLE:ADV`, `BLE:CON`) */
	uint8_t ble_fill = LPM_WHITE;
	const char *ble_label = "BLE:OFF";

	if (ble != NULL) {
		switch (ble->state) {
		case WATCH_BLE_STATE_CONNECTED:
			ble_fill = LPM_GREEN;
			ble_label = "BLE:CON";
			break;
		case WATCH_BLE_STATE_ADVERTISING:
			ble_fill = LPM_YELLOW;
			ble_label = "BLE:ADV";
			break;
		case WATCH_BLE_STATE_ON:
			ble_fill = LPM_CYAN;
			ble_label = "BLE:ON ";
			break;
		case WATCH_BLE_STATE_OFF:
		default:
			ble_fill = LPM_WHITE;
			ble_label = "BLE:OFF";
			break;
		}
	}

	gfx_fill_chamfer_box(4U, 3U, 50U, 15U, ble_fill, LPM_BLACK);
	ui_draw_text(8U, 7U, ble_label, LPM_BLACK, ble_fill, 1U);

	/* 2. Center: USB / Charger Pill when VBUS is present */
	int soc_int = 50;
	bool charging = false;

	if (pwr != NULL) {
		soc_int = CLAMP((int)roundf(pwr->soc_pct), 0, 100);
		charging = pwr->vbus_present &&
			   (pwr->chg_state == WATCH_CHG_TRICKLE ||
			    pwr->chg_state == WATCH_CHG_CC ||
			    pwr->chg_state == WATCH_CHG_CV);

		if (pwr->vbus_present) {
			const char *usb_txt = "USB";
			uint8_t usb_fill = LPM_CYAN;

			if (pwr->chg_state == WATCH_CHG_COMPLETE) {
				usb_txt = "FUL";
				usb_fill = LPM_GREEN;
			} else if (charging) {
				usb_txt = "CHG";
				usb_fill = LPM_YELLOW;
			}
			gfx_fill_chamfer_box(58U, 3U, 27U, 15U, usb_fill, LPM_BLACK);
			ui_draw_text(63U, 7U, usb_txt, LPM_BLACK, usb_fill, 1U);
		}
	}

	/* 3. Right: Battery SoC % + 22x11 Battery Icon */
	char soc_buf[8];

	snprintf(soc_buf, sizeof(soc_buf), "%3d%%", soc_int);
	ui_draw_text(122U, 7U, soc_buf, LPM_BLACK, LPM_WHITE, 1U);
	gfx_draw_battery_icon(150U, 5U, soc_int, charging);
}
