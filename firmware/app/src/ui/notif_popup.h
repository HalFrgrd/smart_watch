/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Ephemeral Full-Screen Notification Popup View (y = 24..175 below Status Bar)
 */

#ifndef SMARTWATCH_UI_NOTIF_POPUP_H_
#define SMARTWATCH_UI_NOTIF_POPUP_H_

#include <stdbool.h>
#include <stdint.h>
#include "events/watch_events.h"

#define NOTIF_AUTODISMISS_MS 30000U

/* Show an ephemeral notification (urgent=true buzzes continuously & never auto-dismisses) */
void notif_popup_show(bool urgent, const char *source,
		      const char *title, const char *body);
void notif_popup_show_ex(bool urgent, bool silent, const char *source,
			 const char *title, const char *body);

/* Parse wire payload: "<flags>:<source>|<title>|<body>" (bit0=urgent, bit1=silent) */
void notif_popup_show_wire(const char *payload);

/* Display 6-digit Bluetooth SMP passkey PIN during authenticated pairing */
void notif_popup_show_pairing_pin(uint32_t passkey);

/* Dismiss active notification and stop any active urgent buzzer alert */
void notif_popup_dismiss(void);

/* Query whether an ephemeral notification is currently active (handles 30s timeout) */
bool notif_popup_is_active(void);

/* Consume and clear pending redraw flag set when a new notification arrives */
bool notif_popup_take_dirty(void);

/* True when an active notification has a long title/source requiring 24 FPS marquee scroll */
bool notif_popup_needs_anim(void);

/* Remaining ms until auto-dismiss (0 if not active or if urgent/no timeout) */
uint32_t notif_popup_remaining_ms(void);

/* Handle physical button input while notification is active */
bool notif_popup_on_input(const struct watch_input_msg *in);

/* Render full-screen notification view (status bar at y=0..23 + body at y=24..175) */
void notif_popup_render(void);

#endif /* SMARTWATCH_UI_NOTIF_POPUP_H_ */
