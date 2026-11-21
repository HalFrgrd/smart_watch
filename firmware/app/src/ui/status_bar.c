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
			ble_fill = LPM_RED;
			ble_label = "BLE:OFF";
			break;
		}
	}

	gfx_fill_chamfer_box(4U, 3U, 50U, 15U, ble_fill, LPM_BLACK);
	ui_draw_text(8U, 7U, ble_label, LPM_BLACK, ble_fill, 1U);

	/* 2. Center: USB Trident Icon Pill when VBUS is present */
	int soc_int = 50;
	int mv = 385;
	bool charging = false;

	if (pwr != NULL) {
		soc_int = CLAMP((int)roundf(pwr->soc_pct), 0, 100);
		mv = CLAMP((int)roundf(pwr->vbat_v * 100.0f), 0, 999);
		charging = pwr->vbus_present &&
			   (pwr->chg_state == WATCH_CHG_TRICKLE ||
			    pwr->chg_state == WATCH_CHG_CC ||
			    pwr->chg_state == WATCH_CHG_CV);

		if (pwr->vbus_present) {
			uint8_t usb_fill = LPM_CYAN;

			if (pwr->chg_state == WATCH_CHG_COMPLETE) {
				usb_fill = LPM_GREEN;
			} else if (charging) {
				usb_fill = LPM_YELLOW;
			}
			gfx_fill_chamfer_box(57U, 3U, 21U, 15U, usb_fill, LPM_BLACK);
			gfx_draw_usb_icon(60U, 6U, LPM_BLACK);
		}
	}

	/* 3. Right: Battery Voltage + SoC % + 22x11 Battery Icon */
	char bat_buf[16];

	snprintf(bat_buf, sizeof(bat_buf), "%d.%02dV %d%%", mv / 100, mv % 100, soc_int);
	uint16_t bat_w = ui_text_width(bat_buf, 1U);
	uint16_t bat_x = (bat_w < 147U) ? (uint16_t)(147U - bat_w) : 80U;

	ui_draw_text(bat_x, 7U, bat_buf, LPM_BLACK, LPM_WHITE, 1U);
	gfx_draw_battery_icon(150U, 5U, soc_int, charging);
}
