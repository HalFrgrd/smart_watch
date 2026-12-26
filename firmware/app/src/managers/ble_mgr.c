/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Bluetooth LE 5.4 Status, Two-Gear Power Manager & Hasio Precision Time Sync (4F05)
 *
 * States published on `chan_ble`:
 *   - WATCH_BLE_STATE_OFF         : Radio disabled (`bt_disable()` / `sdc_disable()`, 0 uA)
 *   - WATCH_BLE_STATE_ON          : Host & Controller enabled, non-advertising standby
 *   - WATCH_BLE_STATE_ADVERTISING : Connectable BLE 5.4 advertising ("Hasio Rev13 A" + BAS)
 *   - WATCH_BLE_STATE_CONNECTED   : Central connected (2-gear conn params: USB vs Battery)
 */

#include "managers/ble_mgr.h"
#include "managers/feedback_mgr.h"
#include "managers/flash_log.h"
#include "managers/hr_mgr.h"
#include "managers/power_mgr.h"
#include "managers/sensor_mgr.h"
#include "managers/time_mgr.h"
#include "ui/night_moon_view.h"
#include "ui/notif_popup.h"
#include "watch_apps/media_app.h"
#include "watch_apps/weather_app.h"

#include <zephyr/zbus/zbus.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/smf.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/hci.h>
#include <zephyr/bluetooth/uuid.h>
#include <zephyr/bluetooth/services/bas.h>
#include <zephyr/settings/settings.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/util.h>

#define BLE_MODE_SETTINGS_KEY "sw/ble_mode"

static const struct bt_data ad_packets[] = {
	BT_DATA_BYTES(BT_DATA_FLAGS, (BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR)),
	BT_DATA_BYTES(BT_DATA_GAP_APPEARANCE,
		      (CONFIG_BT_DEVICE_APPEARANCE & 0xFFU),
		      ((CONFIG_BT_DEVICE_APPEARANCE >> 8) & 0xFFU)),
	BT_DATA_BYTES(BT_DATA_UUID16_ALL,
		      BT_UUID_16_ENCODE(BT_UUID_BAS_VAL)),
	BT_DATA(BT_DATA_NAME_COMPLETE, CONFIG_BT_DEVICE_NAME,
		sizeof(CONFIG_BT_DEVICE_NAME) - 1U),
};

enum ble_power_gear {
	BLE_GEAR_BATTERY = 0, /* Normal battery: CI 45..60 ms, lat 9 (~0.5s), to 10s; adv 500..750 ms */
	BLE_GEAR_FAST    = 1, /* USB_DOCKED:     CI 15..30 ms, lat 0,         to 4s;  adv 100..150 ms */
	BLE_GEAR_NIGHT   = 2, /* NIGHT_SLEEP:    CI 100..150ms, lat 19 (~3s), to 18s; adv 1500..2000ms */
};

static K_MUTEX_DEFINE(ble_mutex);
static struct bt_conn *active_conn;
static bool controller_enabled;
static bool bt_settings_loaded;
static bool adv_running;
static enum ble_power_gear active_adv_gear = BLE_GEAR_BATTERY;
static enum ble_power_gear want_gear = BLE_GEAR_BATTERY;
static int64_t adv_boost_until_ms;
static uint8_t adv_retry_count;

static enum watch_ble_mode target_mode = WATCH_BLE_MODE_ADV;
static enum watch_ble_state cur_state = WATCH_BLE_STATE_OFF;

/*
 * Four immutable fixed-cadence RSSI chart rings (61 points = 60 intervals each):
 *   - Tier 0 (30S): 0.5 s/slot (30 s full width)
 *   - Tier 1 (2M) : 2.0 s/slot (120 s full width, 4x bucket average)
 *   - Tier 2 (10M): 10.0 s/slot (600 s full width, 20x bucket average)
 *   - Tier 3 (1H) : 60.0 s/slot (3600 s full width, 120x bucket average)
 *
 * Once a slot is committed to a tier's ring, its value never changes; new commits
 * translate existing points left by 1 slot (1/60 of chart width) and append on the right.
 */
#define BLE_CHART_PTS  61U
#define BLE_TIER_COUNT 4U

struct ble_rssi_tier {
	uint32_t period_ms;
	uint16_t slot_sec_x2; /* Slot width in 0.5 s units (1, 4, 20, 120) */
	int8_t ring[BLE_CHART_PTS];
	uint8_t head;
	uint8_t count;
	int32_t acc_sum;
	uint16_t acc_count;
	int64_t last_commit_ms;
};

static struct ble_rssi_tier rssi_tiers[BLE_TIER_COUNT] = {
	[0] = { .period_ms =   500U, .slot_sec_x2 =   1U }, /* 30S */
	[1] = { .period_ms =  2000U, .slot_sec_x2 =   4U }, /* 2M  */
	[2] = { .period_ms = 10000U, .slot_sec_x2 =  20U }, /* 10M */
	[3] = { .period_ms = 60000U, .slot_sec_x2 = 120U }, /* 1H  */
};

static bool debug_fast_poll;
static int8_t cur_rssi_dbm = -127;
static uint16_t conn_interval_1p25ms;
static uint16_t conn_latency;
static uint16_t conn_timeout_10ms;
static uint32_t conn_count_total;
static int64_t conn_start_uptime_ms;
static char last_peer_addr[18] = "NONE";

static void ble_sm_work_fn(struct k_work *work);
static void ble_adv_slowdown_work_fn(struct k_work *work);
static void ble_adv_retry_work_fn(struct k_work *work);
static void ble_disc_watchdog_work_fn(struct k_work *work);
static void ble_rssi_work_fn(struct k_work *work);
static K_WORK_DEFINE(ble_sm_work, ble_sm_work_fn);
static K_WORK_DELAYABLE_DEFINE(ble_adv_slowdown_work, ble_adv_slowdown_work_fn);
static K_WORK_DELAYABLE_DEFINE(ble_adv_retry_work, ble_adv_retry_work_fn);
static K_WORK_DELAYABLE_DEFINE(ble_disc_watchdog_work, ble_disc_watchdog_work_fn);
static K_WORK_DELAYABLE_DEFINE(ble_rssi_work, ble_rssi_work_fn);

/* =========================================================================
 * Hasio Companion GATT Service ("HASIO\x01REV13HALFR")
 *   Service UUID : 48415349-4F01-5245-5631-3348414C4652
 *   1. Live Telemetry (Read)                   : 48415349-4F02-5245-5631-3348414C4652
 *   2. Hasio Command  (Write / WriteNR)        : 48415349-4F03-5245-5631-3348414C4652
 *   3. Log Sync Stream(Notify)                 : 48415349-4F04-5245-5631-3348414C4652
 *   4. Precision Time Sync (WriteNR + Notify)  : 48415349-4F05-5245-5631-3348414C4652
 * ========================================================================= */
#define HASIO_SVC_UUID_VAL \
	BT_UUID_128_ENCODE(0x48415349, 0x4F01, 0x5245, 0x5631, 0x3348414C4652)
#define HASIO_TELEM_CHRC_UUID_VAL \
	BT_UUID_128_ENCODE(0x48415349, 0x4F02, 0x5245, 0x5631, 0x3348414C4652)
#define HASIO_CMD_CHRC_UUID_VAL \
	BT_UUID_128_ENCODE(0x48415349, 0x4F03, 0x5245, 0x5631, 0x3348414C4652)
#define HASIO_LOG_CHRC_UUID_VAL \
	BT_UUID_128_ENCODE(0x48415349, 0x4F04, 0x5245, 0x5631, 0x3348414C4652)
#define HASIO_TSYNC_CHRC_UUID_VAL \
	BT_UUID_128_ENCODE(0x48415349, 0x4F05, 0x5245, 0x5631, 0x3348414C4652)

static struct bt_uuid_128 hasio_svc_uuid   = BT_UUID_INIT_128(HASIO_SVC_UUID_VAL);
static struct bt_uuid_128 hasio_telem_uuid = BT_UUID_INIT_128(HASIO_TELEM_CHRC_UUID_VAL);
static struct bt_uuid_128 hasio_cmd_uuid   = BT_UUID_INIT_128(HASIO_CMD_CHRC_UUID_VAL);
static struct bt_uuid_128 hasio_log_uuid   = BT_UUID_INIT_128(HASIO_LOG_CHRC_UUID_VAL);
static struct bt_uuid_128 hasio_tsync_uuid = BT_UUID_INIT_128(HASIO_TSYNC_CHRC_UUID_VAL);

#define HSSF_WIRE_SYNC_START 0x10U
#define HSSF_WIRE_SEG_HDR    0x11U
#define HSSF_WIRE_SEG_CHUNK  0x12U
#define HSSF_WIRE_SYNC_DONE  0x13U

static bool hasio_log_notify_en;
static bool hasio_tsync_notify_en;
static bool log_sync_active;
static bool log_sync_needs_init;
static bool pairing_pin_popup_active;
static uint16_t log_sync_req_boot;
static uint16_t log_sync_req_fseq;
static uint32_t log_sync_req_offset;
static size_t   log_sync_seg_idx;
static uint32_t log_sync_seg_offset;
static uint32_t log_sync_seg_target_sz;
static bool     log_sync_seg_hdr_sent;
static uint32_t log_sync_bytes_sent;

/* =========================================================================
 * Hasio Precision Time Sync (4F05) State Machine & BLE Quiet Window
 *
 * Opcodes:
 *   Phone -> Watch (WriteNR):
 *     0x01 REQ_LOCK (3 B) : [0x01, session_id(u8), beacon_count(u8)]
 *     0x02 PROBE    (11 B): [0x02, session_id(u8), seq(u8), phone_t1_us(i64 LE)]
 *     0x03 COMMIT   (12 B): [0x03, session_id(u8), tz_offset_min(i16 LE), delta_us(i64 LE)]
 *   Watch -> Phone (Notify):
 *     0x81 BEACON   (8 B) : [0x81, session_id(u8), seq(u8), flags(u8), conn_interval_us(u32 LE)]
 *     0x82 REPORT   (24 B): [0x82, session_id(u8), best_seq(u8), flags(u8),
 *                            phone_t1_us(i64 LE), watch_utc_t2_us(i64 LE), hold_us(u32 LE)]
 *     0x83 ACK      (11 B): [0x83, session_id(u8), status(u8), new_watch_utc_us(i64 LE)]
 * ========================================================================= */
#define TSYNC_OP_REQ_LOCK 0x01U
#define TSYNC_OP_PROBE    0x02U
#define TSYNC_OP_COMMIT   0x03U
#define TSYNC_OP_BEACON   0x81U
#define TSYNC_OP_REPORT   0x82U
#define TSYNC_OP_ACK      0x83U

#define TSYNC_FLAG_BOUNDARY_HIT BIT(0)
#define TSYNC_FLAG_CLOCK_UNSET  BIT(1)

#define TSYNC_PROBE_BURST_LEN 8U

enum tsync_state {
	TSYNC_ST_IDLE = 0,
	TSYNC_ST_BEACONING,      /* Emitting phase beacons spaced by 1 CI */
	TSYNC_ST_COLLECT_PROBES, /* Collecting burst probes & watching for >CI/2 gap */
	TSYNC_ST_WAIT_PRE_EVENT, /* Waiting until ~5.0 ms before next CI to queue REPORT */
	TSYNC_ST_AWAIT_COMMIT,   /* REPORT sent; awaiting optional COMMIT or session timeout */
};

static enum tsync_state tsync_st = TSYNC_ST_IDLE;
static uint8_t tsync_session;
static uint8_t tsync_beacon_sent;
static uint8_t tsync_beacon_target;
static uint32_t tsync_ci_us = 45000U;
static uint8_t tsync_probe_count;
static uint8_t tsync_best_seq;
static bool tsync_boundary_hit;
static int64_t tsync_prev_rx_up_us;
static int64_t tsync_evt2_anchor_up_us;
static int64_t tsync_best_t1_us;
static int64_t tsync_best_t2_up_us;
static int64_t tsync_best_t2_utc_us;

static void tsync_step_work_fn(struct k_work *work);
static void tsync_watchdog_work_fn(struct k_work *work);
static void tsync_timer_expiry_fn(struct k_timer *timer);
static K_WORK_DEFINE(tsync_step_work, tsync_step_work_fn);
static K_WORK_DELAYABLE_DEFINE(tsync_watchdog_work, tsync_watchdog_work_fn);
static K_TIMER_DEFINE(tsync_timer, tsync_timer_expiry_fn, NULL);

static bool tsync_is_quiet_window_active_locked(void)
{
	return (tsync_st == TSYNC_ST_BEACONING ||
		tsync_st == TSYNC_ST_COLLECT_PROBES ||
		tsync_st == TSYNC_ST_WAIT_PRE_EVENT);
}

static bool tsync_is_quiet_window_active(void)
{
	(void)k_mutex_lock(&ble_mutex, K_FOREVER);
	bool active = tsync_is_quiet_window_active_locked();

	(void)k_mutex_unlock(&ble_mutex);
	return active;
}

static void tsync_reset_locked(void)
{
	k_timer_stop(&tsync_timer);
	(void)k_work_cancel_delayable(&tsync_watchdog_work);
	tsync_st = TSYNC_ST_IDLE;
	tsync_probe_count = 0U;
	tsync_boundary_hit = false;
	tsync_evt2_anchor_up_us = 0LL;
}

static void tsync_schedule_pre_event_report_locked(void)
{
	tsync_st = TSYNC_ST_WAIT_PRE_EVENT;
	int64_t now_up = time_mgr_get_uptime_us();
	int64_t anchor_up = (tsync_boundary_hit && tsync_evt2_anchor_up_us > 0LL)
		? tsync_evt2_anchor_up_us
		: tsync_best_t2_up_us;
	int64_t elapsed = CLAMP(now_up - anchor_up, 0LL, 1000000LL);
	uint32_t ci_us = CLAMP(tsync_ci_us, 7500U, 200000U);
	uint32_t guard_us = MIN(5500U, ci_us / 4U);
	uint32_t into_ci = (uint32_t)(elapsed % (int64_t)ci_us);
	uint32_t rem_to_evt = ci_us - into_ci;
	uint32_t wait_us = (rem_to_evt > (guard_us + 1500U))
		? (rem_to_evt - guard_us)
		: (rem_to_evt + ci_us - guard_us);

	k_timer_start(&tsync_timer, K_USEC(wait_us), K_NO_WAIT);
}

static void hasio_log_sync_work_fn(struct k_work *work);
static void refresh_conn_info_locked(struct bt_conn *conn);
static bool read_conn_rssi_hci(struct bt_conn *conn, int8_t *rssi_out);
static K_WORK_DELAYABLE_DEFINE(hasio_log_sync_work, hasio_log_sync_work_fn);

static uint16_t clamp_snprintf_len(int n, size_t cap)
{
	if (n <= 0 || cap == 0U) {
		return 0U;
	}
	return ((size_t)n < cap) ? (uint16_t)n : (uint16_t)(cap - 1U);
}

static int format_hasio_live_telemetry(char *buf, size_t cap)
{
	struct watch_power_msg pwr;
	struct watch_sensor_msg sns;
	struct flash_log_info fl;

	power_mgr_get_snapshot(&pwr);
	sensor_mgr_get_snapshot(&sns);
	flash_log_get_info(&fl);

	int soh_10 = CLAMP((int)lroundf(pwr.soh_pct * 10.0f), 0, 1000);

	(void)k_mutex_lock(&ble_mutex, K_FOREVER);
	int rssi = (int)cur_rssi_dbm;
	uint32_t int_ms = ((uint32_t)conn_interval_1p25ms * 5U) / 4U;
	uint16_t lat = conn_latency;

	(void)k_mutex_unlock(&ble_mutex);

	bool finding = feedback_mgr_is_finding_watch();
	int64_t ep_ms = time_mgr_get_utc_epoch_ms();
	int tz_min = (int)time_mgr_get_tz_offset_min();

	int n = snprintf(buf, cap,
			 "{\"soh\":%d,\"chg\":%u,\"usb\":%u,"
			 "\"tte\":%d,\"ttf\":%d,\"st\":%u,"
			 "\"rssi\":%d,\"int\":%u,\"lat\":%u,"
			 "\"kb\":%u,\"find\":%u,\"ep\":%lld,\"tz\":%d}",
			 soh_10,
			 (unsigned int)pwr.chg_state, pwr.vbus_present ? 1U : 0U,
			 (int)pwr.tte_min, (int)pwr.ttf_min,
			 (unsigned int)sns.steps,
			 rssi, (unsigned int)int_ms, (unsigned int)lat,
			 (unsigned int)fl.fs_used_kb,
			 finding ? 1U : 0U, (long long)ep_ms, tz_min);

	return (int)clamp_snprintf_len(n, cap);
}

static ssize_t hasio_telem_read_cb(struct bt_conn *conn, const struct bt_gatt_attr *attr,
				   void *buf, uint16_t len, uint16_t offset)
{
	if (offset == 0U && conn != NULL) {
		(void)k_mutex_lock(&ble_mutex, K_FOREVER);
		refresh_conn_info_locked(conn);
		(void)k_mutex_unlock(&ble_mutex);
	}

	char json[220];
	int n = format_hasio_live_telemetry(json, sizeof(json));

	return bt_gatt_attr_read(conn, attr, buf, len, offset, json, (uint16_t)n);
}

static void hasio_log_ccc_changed(const struct bt_gatt_attr *attr, uint16_t value)
{
	ARG_UNUSED(attr);
	(void)k_mutex_lock(&ble_mutex, K_FOREVER);
	hasio_log_notify_en = (value == BT_GATT_CCC_NOTIFY);
	if (!hasio_log_notify_en) {
		log_sync_active = false;
		log_sync_needs_init = false;
	}
	bool en = hasio_log_notify_en;

	(void)k_mutex_unlock(&ble_mutex);

	if (!en) {
		(void)k_work_cancel_delayable(&hasio_log_sync_work);
	}
}

static void hasio_tsync_ccc_changed(const struct bt_gatt_attr *attr, uint16_t value)
{
	ARG_UNUSED(attr);
	(void)k_mutex_lock(&ble_mutex, K_FOREVER);
	hasio_tsync_notify_en = (value == BT_GATT_CCC_NOTIFY);
	if (!hasio_tsync_notify_en) {
		tsync_reset_locked();
	}
	(void)k_mutex_unlock(&ble_mutex);
}

static ssize_t hasio_cmd_write_cb(struct bt_conn *conn, const struct bt_gatt_attr *attr,
				  const void *buf, uint16_t len, uint16_t offset, uint8_t flags);
static ssize_t hasio_tsync_write_cb(struct bt_conn *conn, const struct bt_gatt_attr *attr,
				    const void *buf, uint16_t len, uint16_t offset, uint8_t flags);

BT_GATT_SERVICE_DEFINE(hasio_companion_svc,
	BT_GATT_PRIMARY_SERVICE(&hasio_svc_uuid),
	BT_GATT_CHARACTERISTIC(&hasio_telem_uuid.uuid,
			       BT_GATT_CHRC_READ,
			       BT_GATT_PERM_READ_AUTHEN,
			       hasio_telem_read_cb, NULL, NULL),
	BT_GATT_CHARACTERISTIC(&hasio_cmd_uuid.uuid,
			       BT_GATT_CHRC_WRITE | BT_GATT_CHRC_WRITE_WITHOUT_RESP,
			       BT_GATT_PERM_WRITE_AUTHEN,
			       NULL, hasio_cmd_write_cb, NULL),
	BT_GATT_CHARACTERISTIC(&hasio_log_uuid.uuid,
			       BT_GATT_CHRC_NOTIFY,
			       BT_GATT_PERM_NONE,
			       NULL, NULL, NULL),
	BT_GATT_CCC(hasio_log_ccc_changed,
		    BT_GATT_PERM_READ_AUTHEN | BT_GATT_PERM_WRITE_AUTHEN),
	BT_GATT_CHARACTERISTIC(&hasio_tsync_uuid.uuid,
			       BT_GATT_CHRC_WRITE | BT_GATT_CHRC_WRITE_WITHOUT_RESP |
			       BT_GATT_CHRC_NOTIFY,
			       BT_GATT_PERM_WRITE_AUTHEN,
			       NULL, hasio_tsync_write_cb, NULL),
	BT_GATT_CCC(hasio_tsync_ccc_changed,
		    BT_GATT_PERM_READ_AUTHEN | BT_GATT_PERM_WRITE_AUTHEN),
);

#define HASIO_ATTR_LOG   (&hasio_companion_svc.attrs[5])
#define HASIO_ATTR_TSYNC (&hasio_companion_svc.attrs[8])

static void tsync_timer_expiry_fn(struct k_timer *timer)
{
	ARG_UNUSED(timer);
	(void)k_work_submit(&tsync_step_work);
}

static void tsync_watchdog_work_fn(struct k_work *work)
{
	ARG_UNUSED(work);
	(void)k_mutex_lock(&ble_mutex, K_FOREVER);
	if (tsync_st != TSYNC_ST_IDLE) {
		tsync_reset_locked();
	}
	(void)k_mutex_unlock(&ble_mutex);
}

static void tsync_step_work_fn(struct k_work *work)
{
	ARG_UNUSED(work);

	(void)k_mutex_lock(&ble_mutex, K_FOREVER);
	struct bt_conn *conn = (active_conn != NULL && hasio_tsync_notify_en)
		? bt_conn_ref(active_conn)
		: NULL;

	if (conn == NULL) {
		tsync_reset_locked();
		(void)k_mutex_unlock(&ble_mutex);
		return;
	}

	if (tsync_st == TSYNC_ST_BEACONING) {
		uint8_t seq = tsync_beacon_sent;
		uint8_t sess = tsync_session;
		uint32_t ci_us = tsync_ci_us;
		uint8_t flags = (time_mgr_get_source() == WATCH_TIME_SRC_UNSET)
			? TSYNC_FLAG_CLOCK_UNSET
			: 0U;

		tsync_beacon_sent++;
		if (tsync_beacon_sent < tsync_beacon_target) {
			k_timer_start(&tsync_timer, K_USEC(ci_us), K_NO_WAIT);
		} else {
			tsync_st = TSYNC_ST_COLLECT_PROBES;
			/*
			 * Continue emitting keepalive beacons every 1 x CI while waiting
			 * for the probe burst so the SoftDevice Controller never applies
			 * peripheral latency = 14 (840 ms sleep) between BEACON #2 and PROBE #0!
			 */
			k_timer_start(&tsync_timer, K_USEC(ci_us), K_NO_WAIT);
		}
		(void)k_mutex_unlock(&ble_mutex);

		uint8_t pkt[8];

		pkt[0] = TSYNC_OP_BEACON;
		pkt[1] = sess;
		pkt[2] = seq;
		pkt[3] = flags;
		sys_put_le32(ci_us, &pkt[4]);
		(void)bt_gatt_notify(conn, HASIO_ATTR_TSYNC, pkt, sizeof(pkt));
		bt_conn_unref(conn);
		return;
	}

	if (tsync_st == TSYNC_ST_COLLECT_PROBES) {
		if (tsync_probe_count == 0U) {
			/*
			 * No probes have arrived yet: emit up to 4 keepalive beacons (spaced
			 * by 1 x CI) to keep peripheral latency = 0 active until the phone's
			 * scheduled burst arrives.
			 */
			if (tsync_beacon_sent < (uint8_t)(tsync_beacon_target + 4U)) {
				uint8_t seq = tsync_beacon_sent++;
				uint8_t sess = tsync_session;
				uint32_t ci_us = tsync_ci_us;
				uint8_t flags = (time_mgr_get_source() == WATCH_TIME_SRC_UNSET)
					? TSYNC_FLAG_CLOCK_UNSET
					: 0U;

				k_timer_start(&tsync_timer, K_USEC(ci_us), K_NO_WAIT);
				(void)k_mutex_unlock(&ble_mutex);

				uint8_t pkt[8];

				pkt[0] = TSYNC_OP_BEACON;
				pkt[1] = sess;
				pkt[2] = seq;
				pkt[3] = flags;
				sys_put_le32(ci_us, &pkt[4]);
				(void)bt_gatt_notify(conn, HASIO_ATTR_TSYNC, pkt, sizeof(pkt));
				bt_conn_unref(conn);
				return;
			}
			tsync_reset_locked();
			(void)k_mutex_unlock(&ble_mutex);
			bt_conn_unref(conn);
			return;
		}
		/* Burst quiet timer fired after probes finished arriving -> arm pre-event REPORT */
		tsync_schedule_pre_event_report_locked();
		(void)k_mutex_unlock(&ble_mutex);
		bt_conn_unref(conn);
		return;
	}

	if (tsync_st == TSYNC_ST_WAIT_PRE_EVENT) {
		int64_t t3_up_us = time_mgr_get_uptime_us();
		uint32_t hold_us = (uint32_t)CLAMP(t3_up_us - tsync_best_t2_up_us,
						   0LL, 2000000LL);
		uint8_t flags = (tsync_boundary_hit ? TSYNC_FLAG_BOUNDARY_HIT : 0U) |
				((time_mgr_get_source() == WATCH_TIME_SRC_UNSET)
					 ? TSYNC_FLAG_CLOCK_UNSET
					 : 0U);
		uint8_t pkt[24];

		pkt[0] = TSYNC_OP_REPORT;
		pkt[1] = tsync_session;
		pkt[2] = tsync_best_seq;
		pkt[3] = flags;
		sys_put_le64((uint64_t)tsync_best_t1_us, &pkt[4]);
		sys_put_le64((uint64_t)tsync_best_t2_utc_us, &pkt[12]);
		sys_put_le32(hold_us, &pkt[20]);

		tsync_st = TSYNC_ST_AWAIT_COMMIT;
		(void)k_work_reschedule(&tsync_watchdog_work, K_MSEC(600));
		(void)k_mutex_unlock(&ble_mutex);

		(void)bt_gatt_notify(conn, HASIO_ATTR_TSYNC, pkt, sizeof(pkt));
		bt_conn_unref(conn);
		return;
	}

	(void)k_mutex_unlock(&ble_mutex);
	bt_conn_unref(conn);
}

static ssize_t hasio_tsync_write_cb(struct bt_conn *conn, const struct bt_gatt_attr *attr,
				    const void *buf, uint16_t len, uint16_t offset, uint8_t flags)
{
	/* Capture watch GRTC uptime & UTC on the very first instruction of ATT write callback */
	int64_t rx_up_us = time_mgr_get_uptime_us();
	int64_t rx_utc_us = time_mgr_epoch_us_at_uptime_us(rx_up_us);

	ARG_UNUSED(attr);
	ARG_UNUSED(flags);

	if (offset != 0U || len < 3U) {
		return BT_GATT_ERR(BT_ATT_ERR_INVALID_ATTRIBUTE_LEN);
	}

	const uint8_t *p = (const uint8_t *)buf;
	uint8_t op = p[0];
	uint8_t sess = p[1];

	if (op == TSYNC_OP_REQ_LOCK) {
		uint8_t count = CLAMP(p[2], 2U, 5U);

		(void)k_mutex_lock(&ble_mutex, K_FOREVER);
		refresh_conn_info_locked(conn);
		tsync_reset_locked();
		tsync_ci_us = (conn_interval_1p25ms > 0U)
			? ((uint32_t)conn_interval_1p25ms * 1250U)
			: 45000U;
		tsync_session = sess;
		tsync_beacon_sent = 0U;
		tsync_beacon_target = count;
		tsync_st = TSYNC_ST_BEACONING;
		(void)k_work_reschedule(&tsync_watchdog_work, K_MSEC(2600));
		(void)k_mutex_unlock(&ble_mutex);

		(void)k_work_submit(&tsync_step_work);
		return len;
	}

	if (op == TSYNC_OP_PROBE && len >= 11U) {
		uint8_t seq = p[2];
		int64_t phone_t1_us = (int64_t)sys_get_le64(&p[3]);

		(void)k_mutex_lock(&ble_mutex, K_FOREVER);
		if (sess != tsync_session ||
		    (tsync_st != TSYNC_ST_BEACONING && tsync_st != TSYNC_ST_COLLECT_PROBES)) {
			(void)k_mutex_unlock(&ble_mutex);
			return len;
		}
		if (tsync_st == TSYNC_ST_BEACONING) {
			k_timer_stop(&tsync_timer);
			tsync_st = TSYNC_ST_COLLECT_PROBES;
		}

		uint32_t ci_us = CLAMP(tsync_ci_us, 7500U, 200000U);
		int64_t gap_thresh_us = (int64_t)MAX(6000U, ci_us / 2U);
		int64_t gap_us = (tsync_probe_count > 0U) ? (rx_up_us - tsync_prev_rx_up_us) : 0LL;

		if (!tsync_boundary_hit) {
			if (tsync_probe_count > 0U && gap_us >= gap_thresh_us) {
				/*
				 * Connection-event boundary detected!
				 * `tsync_best_*` is locked in as the last packet of Event #1,
				 * and `rx_up_us` is the exact start of Event #2.
				 * Continue absorbing remaining Event #2 probes so phone TX
				 * finishes completely before we send REPORT.
				 */
				tsync_boundary_hit = true;
				tsync_evt2_anchor_up_us = rx_up_us;
			} else {
				tsync_best_seq = seq;
				tsync_best_t1_us = phone_t1_us;
				tsync_best_t2_up_us = rx_up_us;
				tsync_best_t2_utc_us = rx_utc_us;
			}
		}

		bool send_wake_keepalive = (tsync_probe_count == 0U);
		uint8_t wake_sess = tsync_session;
		uint8_t wake_seq = tsync_beacon_sent++;
		uint32_t wake_ci_us = tsync_ci_us;

		tsync_prev_rx_up_us = rx_up_us;
		tsync_probe_count++;

		if (seq + 1U >= TSYNC_PROBE_BURST_LEN) {
			/* Final probe of the 8-packet burst arrived -> arm pre-event REPORT now */
			tsync_schedule_pre_event_report_locked();
		} else if (tsync_boundary_hit) {
			/* Already in Event #2: wait up to 10 ms for rest of Event #2 burst */
			k_timer_start(&tsync_timer, K_MSEC(10), K_NO_WAIT);
		} else {
			/* Still in Event #1: fallback if no Event #2 packet arrives */
			k_timer_start(&tsync_timer, K_USEC(ci_us + 25000U), K_NO_WAIT);
		}
		(void)k_mutex_unlock(&ble_mutex);

		/*
		 * CRITICAL for Battery Gear (peripheral latency = 14):
		 * When the first probe of Event #1 arrives, queue a keepalive BEACON TX PDU
		 * immediately so the SoftDevice Controller has pending TX data for Event #2
		 * and is forced by the BLE LL spec to wake up at Event #2 (+1 x CI) instead
		 * of sleeping for 14 connection events (840 ms)!
		 */
		if (send_wake_keepalive) {
			uint8_t pkt[8];

			pkt[0] = TSYNC_OP_BEACON;
			pkt[1] = wake_sess;
			pkt[2] = wake_seq;
			pkt[3] = 0U;
			sys_put_le32(wake_ci_us, &pkt[4]);
			(void)bt_gatt_notify(conn, HASIO_ATTR_TSYNC, pkt, sizeof(pkt));
		}
		return len;
	}

	if (op == TSYNC_OP_COMMIT && len >= 12U) {
		int16_t tz_min = (int16_t)sys_get_le16(&p[2]);
		int64_t delta_us = (int64_t)sys_get_le64(&p[4]);

		(void)k_mutex_lock(&ble_mutex, K_FOREVER);
		bool can_notify = hasio_tsync_notify_en;

		tsync_reset_locked();
		(void)k_mutex_unlock(&ble_mutex);

		(void)time_mgr_set_tz_offset_min(tz_min);
		int err = time_mgr_apply_delta_us(delta_us, WATCH_TIME_SRC_BLE);
		int64_t new_utc_us = time_mgr_get_utc_epoch_us();

		printk("[BLE][TSYNC] Committed delta=%+lld us (tz=%+d min, utc=%u, err=%d)\n",
		       (long long)delta_us, (int)tz_min,
		       (unsigned int)time_mgr_get_unix_sec(), err);

		if (can_notify) {
			uint8_t ack[11];

			ack[0] = TSYNC_OP_ACK;
			ack[1] = sess;
			ack[2] = (err == 0) ? 0U : 1U;
			sys_put_le64((uint64_t)new_utc_us, &ack[3]);
			(void)bt_gatt_notify(conn, HASIO_ATTR_TSYNC, ack, sizeof(ack));
		}
		return len;
	}

	return len;
}

static void hasio_log_sync_work_fn(struct k_work *work)
{
	ARG_UNUSED(work);

	if (tsync_is_quiet_window_active()) {
		(void)k_work_reschedule(&hasio_log_sync_work, K_MSEC(120));
		return;
	}

	(void)k_mutex_lock(&ble_mutex, K_FOREVER);
	struct bt_conn *conn = (active_conn != NULL) ? bt_conn_ref(active_conn) : NULL;
	bool can_sync = (conn != NULL && hasio_log_notify_en && log_sync_active);
	bool needs_init = log_sync_needs_init;
	uint16_t req_boot = log_sync_req_boot;
	uint16_t req_fseq = log_sync_req_fseq;
	uint32_t req_off  = log_sync_req_offset;
	bool fast_gear = (want_gear == BLE_GEAR_FAST);

	if (!can_sync) {
		log_sync_active = false;
		log_sync_needs_init = false;
	} else if (needs_init) {
		log_sync_needs_init = false;
	}
	(void)k_mutex_unlock(&ble_mutex);

	if (!can_sync) {
		if (conn != NULL) {
			bt_conn_unref(conn);
		}
		return;
	}

	if (needs_init) {
		uint32_t start_off = 0U;
		uint16_t segs_to_send = 0U;
		uint32_t total_bytes = 0U;

		log_sync_seg_idx = flash_log_plan_sync(req_boot, req_fseq, req_off,
						       &start_off, &segs_to_send, &total_bytes);
		log_sync_seg_offset = start_off;
		log_sync_seg_target_sz = 0U;
		log_sync_seg_hdr_sent = false;
		log_sync_bytes_sent = 0U;

		struct flash_log_info fl_start;

		flash_log_get_info(&fl_start);

		uint8_t start_pkt[14];

		start_pkt[0] = HSSF_WIRE_SYNC_START;
		sys_put_le16(segs_to_send, &start_pkt[1]);
		sys_put_le16(0U, &start_pkt[3]);
		sys_put_le32(total_bytes, &start_pkt[5]);
		sys_put_le16(fl_start.boot_id, &start_pkt[9]);
		sys_put_le16(fl_start.active_file_seq, &start_pkt[11]);
		start_pkt[13] = 0U;

		int s_err = bt_gatt_notify(conn, HASIO_ATTR_LOG, start_pkt, sizeof(start_pkt));

		if (s_err == -ENOMEM || s_err == -EAGAIN) {
			(void)k_mutex_lock(&ble_mutex, K_FOREVER);
			log_sync_needs_init = true;
			(void)k_mutex_unlock(&ble_mutex);
			bt_conn_unref(conn);
			(void)k_work_reschedule(&hasio_log_sync_work, K_MSEC(20));
			return;
		}
		printk("[BLE][HASIO] Starting HSSF sync from b%05u_%03u@%u -> %u segs, %u B\n",
		       (unsigned int)req_boot, (unsigned int)req_fseq, (unsigned int)req_off,
		       (unsigned int)segs_to_send, (unsigned int)total_bytes);
	}

	uint16_t mtu = bt_gatt_get_mtu(conn);
	size_t max_att = (mtu > 3U) ? (size_t)(mtu - 3U) : 20U;

	if (max_att > 243U) {
		max_att = 243U;
	}
	size_t max_chunk_data = (max_att > 9U) ? (max_att - 9U) : 11U;

	uint8_t pkt[243];
	int pushed = 0;

	while (pushed < 3) {
		struct flash_log_seg_info seg;

		if (!flash_log_get_segment_at(log_sync_seg_idx, &seg)) {
			struct flash_log_info fl_end;

			flash_log_get_info(&fl_end);

			uint8_t eof_pkt[9];

			eof_pkt[0] = HSSF_WIRE_SYNC_DONE;
			sys_put_le32(log_sync_bytes_sent, &eof_pkt[1]);
			sys_put_le16(fl_end.boot_id, &eof_pkt[5]);
			sys_put_le16(fl_end.active_file_seq, &eof_pkt[7]);

			int eof_err = bt_gatt_notify(conn, HASIO_ATTR_LOG, eof_pkt, sizeof(eof_pkt));

			if (eof_err == -ENOMEM || eof_err == -EAGAIN) {
				break;
			}
			(void)k_mutex_lock(&ble_mutex, K_FOREVER);
			log_sync_active = false;
			(void)k_mutex_unlock(&ble_mutex);
			bt_conn_unref(conn);
			return;
		}

		if (!log_sync_seg_hdr_sent) {
			log_sync_seg_target_sz = seg.size;
			if (log_sync_seg_offset >= log_sync_seg_target_sz) {
				log_sync_seg_idx++;
				log_sync_seg_offset = 0U;
				continue;
			}

			uint8_t hdr_pkt[13];

			hdr_pkt[0] = HSSF_WIRE_SEG_HDR;
			sys_put_le16(seg.boot_id, &hdr_pkt[1]);
			sys_put_le16(seg.file_seq, &hdr_pkt[3]);
			sys_put_le32(log_sync_seg_offset, &hdr_pkt[5]);
			sys_put_le32(log_sync_seg_target_sz, &hdr_pkt[9]);

			int h_err = bt_gatt_notify(conn, HASIO_ATTR_LOG, hdr_pkt, sizeof(hdr_pkt));

			if (h_err == -ENOMEM || h_err == -EAGAIN) {
				break;
			}
			log_sync_seg_hdr_sent = true;
			pushed++;
			continue;
		}

		if (log_sync_seg_offset >= log_sync_seg_target_sz) {
			log_sync_seg_idx++;
			log_sync_seg_offset = 0U;
			log_sync_seg_hdr_sent = false;
			continue;
		}

		uint32_t rem = log_sync_seg_target_sz - log_sync_seg_offset;
		size_t want = (max_chunk_data < (size_t)rem) ? max_chunk_data : (size_t)rem;
		int rd = flash_log_read_chunk(seg.boot_id, seg.file_seq,
					      log_sync_seg_offset, &pkt[9], want);

		if (rd <= 0) {
			log_sync_seg_idx++;
			log_sync_seg_offset = 0U;
			log_sync_seg_hdr_sent = false;
			continue;
		}

		pkt[0] = HSSF_WIRE_SEG_CHUNK;
		sys_put_le16(seg.boot_id, &pkt[1]);
		sys_put_le16(seg.file_seq, &pkt[3]);
		sys_put_le32(log_sync_seg_offset, &pkt[5]);

		int err = bt_gatt_notify(conn, HASIO_ATTR_LOG, pkt, (uint16_t)(9 + rd));

		if (err == -ENOMEM || err == -EAGAIN) {
			break;
		}
		log_sync_seg_offset += (uint32_t)rd;
		log_sync_bytes_sent += (uint32_t)rd;
		pushed++;
	}

	bt_conn_unref(conn);
	(void)k_mutex_lock(&ble_mutex, K_FOREVER);
	bool still_active = log_sync_active && hasio_log_notify_en;

	(void)k_mutex_unlock(&ble_mutex);
	if (still_active) {
		(void)k_work_reschedule(&hasio_log_sync_work,
					K_MSEC(fast_gear ? 12 : 16));
	}
}

static bool parse_quiet_hours_args(const char *s, bool *en_out,
				   uint16_t *start_out, uint16_t *end_out)
{
	char *endp = NULL;
	unsigned long en = strtoul(s, &endp, 10);

	if (endp == s || *endp != ':') {
		return false;
	}
	const char *p2 = endp + 1;
	unsigned long s_min = strtoul(p2, &endp, 10);

	if (endp == p2 || *endp != ':') {
		return false;
	}
	const char *p3 = endp + 1;
	unsigned long e_min = strtoul(p3, &endp, 10);

	if (endp == p3 || s_min >= 1440UL || e_min >= 1440UL) {
		return false;
	}
	*en_out = (en != 0UL);
	*start_out = (uint16_t)s_min;
	*end_out = (uint16_t)e_min;
	return true;
}

static ssize_t hasio_cmd_write_cb(struct bt_conn *conn, const struct bt_gatt_attr *attr,
				  const void *buf, uint16_t len, uint16_t offset, uint8_t flags)
{
	ARG_UNUSED(conn);
	ARG_UNUSED(attr);
	ARG_UNUSED(flags);

	if (offset != 0U || len == 0U || len > 243U) {
		return BT_GATT_ERR(BT_ATT_ERR_INVALID_ATTRIBUTE_LEN);
	}

	/* Binary album cover art chunk: 'A','R','T', start_row, packed 3-bit pixels */
	if (len >= (4U + MEDIA_ART_ROW_BYTES) && memcmp(buf, "ART", 3) == 0) {
		media_app_handle_art_chunk((const uint8_t *)buf, len);
		(void)zbus_chan_notify(&chan_time, K_NO_WAIT);
		return len;
	}

	/* Binary rain radar map chunk: 'R','A','D', start_row, packed 88B/row 4bpp pixels */
	if (len >= (4U + WEATHER_RADAR_ROW_BYTES) && memcmp(buf, "RAD", 3) == 0) {
		if (weather_app_handle_radar_chunk((const uint8_t *)buf, len)) {
			(void)zbus_chan_notify(&chan_time, K_NO_WAIT);
		}
		return len;
	}

	/* Binary night-sleep moon bitmap chunk: 'M','O','N', start_row, packed 18B/row 1bpp */
	if (len >= (4U + NIGHT_MOON_ROW_BYTES) && memcmp(buf, "MON", 3) == 0) {
		if (night_moon_view_handle_chunk((const uint8_t *)buf, len)) {
			(void)zbus_chan_notify(&chan_time, K_NO_WAIT);
		}
		return len;
	}

	char cmd[244];
	size_t cmd_len = len;

	memcpy(cmd, buf, len);
	while (cmd_len > 0U && (cmd[cmd_len - 1U] == '\r' || cmd[cmd_len - 1U] == '\n')) {
		cmd_len--;
	}
	cmd[cmd_len] = '\0';

	if (strncmp(cmd, "FIND", 4) == 0 && (cmd[4] == '\0' || cmd[4] == ':')) {
		enum watch_tune_id tune = WATCH_TUNE_MAX_4KHZ_LOUD;

		if (cmd[4] == ':' && cmd[5] >= '0' && cmd[5] < ('0' + (int)WATCH_TUNE_COUNT)) {
			tune = (enum watch_tune_id)(cmd[5] - '0');
		}
		printk("[BLE][HASIO] Starting Find My Watch (tune=%u)\n", (unsigned int)tune);
		feedback_mgr_start_find_my_watch(tune);
	} else if (strcmp(cmd, "STOP") == 0) {
		printk("[BLE][HASIO] Stopping Find My Watch / melody\n");
		feedback_mgr_stop_find_my_watch();
	} else if (strcmp(cmd, "NOTIF_CLEAR") == 0) {
		printk("[BLE][HASIO] Dismissing ephemeral notification\n");
		pairing_pin_popup_active = false;
		notif_popup_dismiss();
		(void)zbus_chan_notify(&chan_time, K_NO_WAIT);
	} else if (strncmp(cmd, "NOTIF:", 6) == 0) {
		printk("[BLE][HASIO] Notification: %s\n", cmd + 6);
		pairing_pin_popup_active = false;
		notif_popup_show_wire(cmd + 6);
		(void)zbus_chan_notify(&chan_time, K_NO_WAIT);
	} else if (strncmp(cmd, "QUIET:", 6) == 0) {
		bool en = false;
		uint16_t s_min = 22U * 60U;
		uint16_t e_min = 7U * 60U;

		if (parse_quiet_hours_args(cmd + 6, &en, &s_min, &e_min)) {
			feedback_mgr_set_quiet_hours(en, s_min, e_min);
			printk("[BLE][HASIO] Quiet hours -> %s (%02u:%02u - %02u:%02u)\n",
			       en ? "ON" : "OFF",
			       (unsigned int)(s_min / 60U), (unsigned int)(s_min % 60U),
			       (unsigned int)(e_min / 60U), (unsigned int)(e_min % 60U));
			(void)zbus_chan_notify(&chan_time, K_NO_WAIT);
		}
	} else if (strcmp(cmd, "MEDIA_CLEAR") == 0) {
		media_app_clear();
		(void)zbus_chan_notify(&chan_time, K_NO_WAIT);
	} else if (strcmp(cmd, "ART_CLEAR") == 0) {
		media_app_clear_art();
		(void)zbus_chan_notify(&chan_time, K_NO_WAIT);
	} else if (strncmp(cmd, "MEDIA:", 6) == 0) {
		media_app_handle_wire_meta(cmd + 6);
		(void)zbus_chan_notify(&chan_time, K_NO_WAIT);
	} else if (strncmp(cmd, "WEATHER:", 8) == 0) {
		weather_app_handle_wire_meta(cmd + 8);
		(void)zbus_chan_notify(&chan_time, K_NO_WAIT);
	} else if (strcmp(cmd, "LIGHT") == 0) {
		feedback_mgr_trigger_backlight_5s();
	} else if (strcmp(cmd, "UNPAIR") == 0) {
		printk("[BLE][SMP] Unpair requested by companion app; clearing bonds\n");
		(void)bt_unpair(BT_ID_DEFAULT, NULL);
	} else if (strncmp(cmd, "HSSF_SYNC", 9) == 0 &&
		   (cmd[9] == '\0' || cmd[9] == ':')) {
		uint16_t r_boot = 0U;
		uint16_t r_fseq = 0U;
		uint32_t r_off = 0U;

		if (cmd[9] == ':') {
			char *ep1 = NULL;
			unsigned long b = strtoul(cmd + 10, &ep1, 10);

			if (ep1 != (cmd + 10) && *ep1 == ':') {
				char *ep2 = NULL;
				unsigned long s = strtoul(ep1 + 1, &ep2, 10);

				if (ep2 != (ep1 + 1) && *ep2 == ':') {
					unsigned long o = strtoul(ep2 + 1, NULL, 10);

					r_boot = (uint16_t)MIN(b, 65535UL);
					r_fseq = (uint16_t)MIN(s, 65535UL);
					r_off = (uint32_t)o;
				}
			}
		}
		(void)k_mutex_lock(&ble_mutex, K_FOREVER);
		log_sync_req_boot = r_boot;
		log_sync_req_fseq = r_fseq;
		log_sync_req_offset = r_off;
		log_sync_needs_init = true;
		log_sync_active = true;
		(void)k_mutex_unlock(&ble_mutex);
		(void)k_work_reschedule(&hasio_log_sync_work, K_MSEC(5));
	}

	return len;
}

/* =========================================================================
 * BLE State Machine & Connection Management
 * ========================================================================= */
static void publish_ble_if_changed_locked(bool force)
{
	static enum watch_ble_mode last_pub_mode = WATCH_BLE_MODE_COUNT;
	static enum watch_ble_state last_pub_state = (enum watch_ble_state)99;
	static enum ble_power_gear last_pub_gear = (enum ble_power_gear)99;

	if (!force &&
	    target_mode == last_pub_mode &&
	    cur_state == last_pub_state &&
	    want_gear == last_pub_gear) {
		return;
	}

	last_pub_mode = target_mode;
	last_pub_state = cur_state;
	last_pub_gear = want_gear;

	struct watch_ble_msg msg = {
		.mode = target_mode,
		.state = cur_state,
		.fast_gear = (want_gear == BLE_GEAR_FAST),
		.night_gear = (want_gear == BLE_GEAR_NIGHT),
	};

	(void)zbus_chan_pub(&chan_ble, &msg, K_MSEC(20));
}

static void update_conn_gear(struct bt_conn *conn, enum ble_power_gear gear)
{
	if (conn == NULL) {
		return;
	}

	/*
	 * USB_DOCKED  : 15..30 ms,   latency 0,  4 s timeout
	 * Battery     : 45..60 ms,   latency 9  (~0.45..0.6 s idle wake), 10 s timeout
	 * Night Sleep : 100..150 ms, latency 19 (~2.0..3.0 s idle wake),  18 s timeout
	 */
	struct bt_le_conn_param param;

	if (gear == BLE_GEAR_FAST) {
		param.interval_min = 12U;
		param.interval_max = 24U;
		param.latency      = 0U;
		param.timeout      = 400U;
	} else if (gear == BLE_GEAR_NIGHT) {
		param.interval_min = 80U;
		param.interval_max = 120U;
		param.latency      = 19U;
		param.timeout      = 1800U;
	} else {
		param.interval_min = 36U;
		param.interval_max = 48U;
		param.latency      = 9U;
		param.timeout      = 1000U;
	}

	(void)bt_conn_le_param_update(conn, &param);
}

static int start_adv_with_gear(enum ble_power_gear gear)
{
	/*
	 * USB_DOCKED  : 100..150 ms fast discovery
	 * Battery     : 500..750 ms low-power (Doze-friendly)
	 * Night Sleep : 1500..2000 ms ultra-low-power overnight
	 */
	uint32_t int_min = (gear == BLE_GEAR_FAST)  ? 0x00A0U :
			   (gear == BLE_GEAR_NIGHT) ? 0x0960U : 0x0320U;
	uint32_t int_max = (gear == BLE_GEAR_FAST)  ? 0x00F0U :
			   (gear == BLE_GEAR_NIGHT) ? 0x0C80U : 0x04B0U;

	struct bt_le_adv_param adv_param = BT_LE_ADV_PARAM_INIT(
		BT_LE_ADV_OPT_CONN,
		int_min,
		int_max,
		NULL);

	int err = bt_le_adv_start(&adv_param, ad_packets, ARRAY_SIZE(ad_packets), NULL, 0U);

	if (err == 0 || err == -EALREADY) {
		adv_running = true;
		active_adv_gear = gear;
		return 0;
	}
	return err;
}

static void refresh_conn_info_locked(struct bt_conn *conn)
{
	struct bt_conn_info info;

	if (conn == NULL || bt_conn_get_info(conn, &info) != 0) {
		return;
	}
	conn_interval_1p25ms = (uint16_t)(info.le.interval_us / 1250U);
	conn_latency = info.le.latency;
	conn_timeout_10ms = info.le.timeout;
	if (info.le.dst != NULL) {
		const uint8_t *a = info.le.dst->a.val;

		snprintf(last_peer_addr, sizeof(last_peer_addr),
			 "%02X:%02X:%02X:%02X:%02X:%02X",
			 a[5], a[4], a[3], a[2], a[1], a[0]);
	}
}

static void push_rssi_sample_locked(int8_t rssi)
{
	int64_t now_ms = k_uptime_get();

	for (uint8_t t = 0U; t < BLE_TIER_COUNT; t++) {
		struct ble_rssi_tier *tr = &rssi_tiers[t];

		tr->acc_sum += (int32_t)rssi;
		tr->acc_count++;

		if (tr->count == 0U ||
		    (now_ms - tr->last_commit_ms) >= (int64_t)tr->period_ms) {
			int32_t avg = (tr->acc_sum >= 0)
				? ((tr->acc_sum + (int32_t)(tr->acc_count / 2U)) /
				   (int32_t)tr->acc_count)
				: ((tr->acc_sum - (int32_t)(tr->acc_count / 2U)) /
				   (int32_t)tr->acc_count);

			tr->ring[tr->head] = (int8_t)CLAMP(avg, -120, 20);
			tr->head = (uint8_t)((tr->head + 1U) % BLE_CHART_PTS);
			if (tr->count < BLE_CHART_PTS) {
				tr->count++;
			}
			tr->acc_sum = 0;
			tr->acc_count = 0U;
			tr->last_commit_ms = now_ms;
		}
	}
}

static bool read_conn_rssi_hci(struct bt_conn *conn, int8_t *rssi_out)
{
	uint16_t handle = 0U;

	if (conn == NULL || bt_hci_get_conn_handle(conn, &handle) != 0) {
		return false;
	}

	struct net_buf *buf = bt_hci_cmd_alloc(K_MSEC(50));

	if (buf == NULL) {
		return false;
	}

	struct bt_hci_cp_read_rssi *cp = net_buf_add(buf, sizeof(*cp));

	cp->handle = sys_cpu_to_le16(handle);

	struct net_buf *rsp = NULL;
	int err = bt_hci_cmd_send_sync(BT_HCI_OP_READ_RSSI, buf, &rsp);

	if (err != 0 || rsp == NULL) {
		if (rsp != NULL) {
			net_buf_unref(rsp);
		}
		return false;
	}

	bool ok = false;

	if (rsp->len >= sizeof(struct bt_hci_rp_read_rssi)) {
		const struct bt_hci_rp_read_rssi *rp =
			(const struct bt_hci_rp_read_rssi *)rsp->data;

		if (rp->status == 0U && rp->rssi <= 20 && rp->rssi >= -120) {
			*rssi_out = rp->rssi;
			ok = true;
		}
	}
	net_buf_unref(rsp);
	return ok;
}

static void ble_rssi_work_fn(struct k_work *work)
{
	ARG_UNUSED(work);

	if (tsync_is_quiet_window_active()) {
		return;
	}

	(void)k_mutex_lock(&ble_mutex, K_FOREVER);
	struct bt_conn *conn = (active_conn != NULL) ? bt_conn_ref(active_conn) : NULL;
	bool fast_ui = debug_fast_poll;

	(void)k_mutex_unlock(&ble_mutex);

	if (conn != NULL) {
		int8_t rssi = -127;
		bool got_rssi = read_conn_rssi_hci(conn, &rssi);

		(void)k_mutex_lock(&ble_mutex, K_FOREVER);
		refresh_conn_info_locked(conn);
		if (got_rssi) {
			cur_rssi_dbm = rssi;
			push_rssi_sample_locked(rssi);
		} else if (cur_rssi_dbm > -120) {
			/* Keep chart advancing at 2 Hz with last valid RSSI if HCI read is busy */
			push_rssi_sample_locked(cur_rssi_dbm);
		}
		if (fast_ui) {
			publish_ble_if_changed_locked(true);
		}
		(void)k_mutex_unlock(&ble_mutex);
		bt_conn_unref(conn);

		/* Only poll RSSI continuously (2 Hz) when viewing the on-watch BLE debug screen */
		if (fast_ui) {
			(void)k_work_reschedule(&ble_rssi_work, K_MSEC(500));
		}
	} else {
		(void)k_mutex_lock(&ble_mutex, K_FOREVER);
		cur_rssi_dbm = -127;
		if (fast_ui) {
			publish_ble_if_changed_locked(true);
		}
		(void)k_mutex_unlock(&ble_mutex);
		if (fast_ui) {
			(void)k_work_reschedule(&ble_rssi_work, K_MSEC(500));
		}
	}
}

/* =========================================================================
 * Event-Driven Hierarchical State Machine (Zephyr SMF + Ancestor Support)
 *
 * Hierarchy:
 *   - BLE_ST_BOOT_INIT
 *   - BLE_ST_DISABLED          (WATCH_BLE_STATE_OFF)
 *   - BLE_ST_STANDBY           (WATCH_BLE_STATE_ON)
 *   - BLE_ST_ADVERTISING       (Parent -> WATCH_BLE_STATE_ADVERTISING)
 *       ├── BLE_ST_ADV_FAST    (100..150 ms USB or 30 s boost window)
 *       ├── BLE_ST_ADV_SLOW    (800..1200 ms ultra-low-power battery)
 *       └── BLE_ST_ADV_BACKOFF (250 ms retry timer on controller busy)
 *   - BLE_ST_CONNECTED         (Parent -> WATCH_BLE_STATE_CONNECTED)
 *       ├── BLE_ST_CONN_HANDSHAKE     (Unencrypted L1 / awaiting SMP)
 *       ├── BLE_ST_CONN_PAIRING_PIN   (6-digit passkey popup active)
 *       ├── BLE_ST_CONN_SECURED       (Encrypted L2+ -> telemetry & log sync)
 *       └── BLE_ST_CONN_DISCONNECTING (bt_conn_disconnect in flight + 3 s watchdog)
 * ========================================================================= */
enum ble_sm_state_id {
	BLE_ST_BOOT_INIT = 0,
	BLE_ST_DISABLED,
	BLE_ST_STANDBY,
	BLE_ST_ADVERTISING,
	BLE_ST_ADV_FAST,
	BLE_ST_ADV_SLOW,
	BLE_ST_ADV_BACKOFF,
	BLE_ST_CONNECTED,
	BLE_ST_CONN_HANDSHAKE,
	BLE_ST_CONN_PAIRING_PIN,
	BLE_ST_CONN_SECURED,
	BLE_ST_CONN_DISCONNECTING,
	BLE_ST_COUNT
};

enum ble_sm_evt_type {
	BLE_EVT_NONE = 0,
	BLE_EVT_INIT,
	BLE_EVT_TARGET_MODE,
	BLE_EVT_GEAR_CHANGED,
	BLE_EVT_ADV_BOOST_EXPIRED,
	BLE_EVT_ADV_START_ERR,
	BLE_EVT_ADV_RETRY_TIMER,
	BLE_EVT_BT_CONNECTED,
	BLE_EVT_BT_CONNECT_ERR,
	BLE_EVT_BT_DISCONNECTED,
	BLE_EVT_AUTH_PIN_DISPLAY,
	BLE_EVT_AUTH_CANCEL,
	BLE_EVT_SECURITY_OK,
	BLE_EVT_SECURITY_RETRY,
	BLE_EVT_SECURITY_FAIL,
	BLE_EVT_DISC_TIMEOUT,
};

struct ble_sm_event {
	enum ble_sm_evt_type type;
	uint32_t param;
};

struct ble_sm_ctx {
	struct smf_ctx ctx;
	struct ble_sm_event evt;
	uint32_t pending_passkey;
};

K_MSGQ_DEFINE(ble_sm_msgq, sizeof(struct ble_sm_event), 16, 4);
static struct ble_sm_ctx ble_sm;
static const struct smf_state ble_states[BLE_ST_COUNT];

static void ble_sm_post_event(enum ble_sm_evt_type type, uint32_t param)
{
	struct ble_sm_event evt = {
		.type = type,
		.param = param,
	};

	if (k_msgq_put(&ble_sm_msgq, &evt, K_NO_WAIT) != 0) {
		struct ble_sm_event dropped;

		(void)k_msgq_get(&ble_sm_msgq, &dropped, K_NO_WAIT);
		(void)k_msgq_put(&ble_sm_msgq, &evt, K_NO_WAIT);
	}
	(void)k_work_submit(&ble_sm_work);
}

static void dismiss_pairing_pin_popup_if_active(void)
{
	if (pairing_pin_popup_active) {
		pairing_pin_popup_active = false;
		notif_popup_dismiss();
		(void)zbus_chan_notify(&chan_time, K_NO_WAIT);
	}
}

static bool ensure_controller_enabled_locked(void)
{
	if (!controller_enabled) {
		int err = bt_enable(NULL);

		if (err != 0 && err != -EALREADY) {
			printk("[BLE][ERR] bt_enable failed (%d)\n", err);
			return false;
		}
		controller_enabled = true;
		if (IS_ENABLED(CONFIG_BT_SETTINGS) && !bt_settings_loaded) {
			int serr = settings_load_subtree("bt");

			if (serr != 0) {
				printk("[BLE][ERR] settings_load_subtree(bt) failed (%d)\n", serr);
			}
			bt_settings_loaded = true;
		}
	}
	return true;
}

static void disable_controller_locked(void)
{
	if (controller_enabled) {
		int err = bt_disable();

		if (err == 0 || err == -EALREADY) {
			controller_enabled = false;
			/*
			 * Zephyr bt_disable() clears BT_DEV_READY, bt_dev.id_count,
			 * and RAM bond keys; bt_settings MUST be reloaded on next
			 * bt_enable() before advertising can start again.
			 */
			bt_settings_loaded = false;
			adv_running = false;
		} else {
			printk("[BLE][ERR] bt_disable failed (%d)\n", err);
		}
	}
}

static bool should_use_fast_adv_locked(void)
{
	int64_t now_ms = k_uptime_get();
	bool boost_active = (want_gear == BLE_GEAR_BATTERY && now_ms < adv_boost_until_ms);

	return (want_gear == BLE_GEAR_FAST) || boost_active;
}

static void schedule_adv_boost_timer_if_needed_locked(void)
{
	int64_t now_ms = k_uptime_get();
	bool boost_active = (want_gear == BLE_GEAR_BATTERY && now_ms < adv_boost_until_ms);

	if (boost_active) {
		int64_t rem_ms = (adv_boost_until_ms - now_ms) + 25LL;

		(void)k_work_reschedule(&ble_adv_slowdown_work,
					K_MSEC((uint32_t)CLAMP(rem_ms, 50LL, 31000LL)));
	} else {
		(void)k_work_cancel_delayable(&ble_adv_slowdown_work);
	}
}

static const struct smf_state *target_disconnected_state_locked(void)
{
	if (target_mode == WATCH_BLE_MODE_OFF) {
		return &ble_states[BLE_ST_DISABLED];
	}
	if (target_mode == WATCH_BLE_MODE_ON) {
		return &ble_states[BLE_ST_STANDBY];
	}
	return &ble_states[should_use_fast_adv_locked() ? BLE_ST_ADV_FAST : BLE_ST_ADV_SLOW];
}

/* --- 1. BLE_ST_BOOT_INIT --- */
static void st_boot_init_entry(void *obj)
{
	ARG_UNUSED(obj);
	cur_state = WATCH_BLE_STATE_OFF;
	ble_sm_post_event(BLE_EVT_INIT, 0U);
}

static enum smf_state_result st_boot_init_run(void *obj)
{
	struct ble_sm_ctx *s = (struct ble_sm_ctx *)obj;

	if (active_conn != NULL) {
		smf_set_state(SMF_CTX(s), &ble_states[BLE_ST_CONN_HANDSHAKE]);
	} else {
		smf_set_state(SMF_CTX(s), target_disconnected_state_locked());
	}
	return SMF_EVENT_HANDLED;
}

/* --- 2. BLE_ST_DISABLED (WATCH_BLE_STATE_OFF) --- */
static void st_disabled_entry(void *obj)
{
	ARG_UNUSED(obj);
	hr_mgr_on_ble_disabling();
	if (adv_running) {
		(void)bt_le_adv_stop();
		adv_running = false;
	}
	disable_controller_locked();
	cur_state = WATCH_BLE_STATE_OFF;
	publish_ble_if_changed_locked(false);
}

static enum smf_state_result st_disabled_run(void *obj)
{
	struct ble_sm_ctx *s = (struct ble_sm_ctx *)obj;

	if (s->evt.type == BLE_EVT_BT_CONNECTED && active_conn != NULL) {
		smf_set_state(SMF_CTX(s), &ble_states[BLE_ST_CONN_HANDSHAKE]);
		return SMF_EVENT_HANDLED;
	}
	if (target_mode != WATCH_BLE_MODE_OFF) {
		smf_set_state(SMF_CTX(s), target_disconnected_state_locked());
	}
	return SMF_EVENT_HANDLED;
}

/* --- 3. BLE_ST_STANDBY (WATCH_BLE_STATE_ON) --- */
static void st_standby_entry(void *obj)
{
	ARG_UNUSED(obj);
	if (adv_running) {
		(void)bt_le_adv_stop();
		adv_running = false;
	}
	if (ensure_controller_enabled_locked()) {
		cur_state = WATCH_BLE_STATE_ON;
	} else {
		cur_state = WATCH_BLE_STATE_OFF;
	}
	publish_ble_if_changed_locked(false);
}

static enum smf_state_result st_standby_run(void *obj)
{
	struct ble_sm_ctx *s = (struct ble_sm_ctx *)obj;

	if (s->evt.type == BLE_EVT_BT_CONNECTED && active_conn != NULL) {
		smf_set_state(SMF_CTX(s), &ble_states[BLE_ST_CONN_HANDSHAKE]);
		return SMF_EVENT_HANDLED;
	}
	if (target_mode != WATCH_BLE_MODE_ON) {
		smf_set_state(SMF_CTX(s), target_disconnected_state_locked());
	}
	return SMF_EVENT_HANDLED;
}

/* --- 4. BLE_ST_ADVERTISING (Parent of ADV_FAST, ADV_SLOW, ADV_BACKOFF) --- */
static void st_advertising_entry(void *obj)
{
	ARG_UNUSED(obj);
	(void)ensure_controller_enabled_locked();
	adv_retry_count = 0U;
}

static enum smf_state_result st_advertising_run(void *obj)
{
	struct ble_sm_ctx *s = (struct ble_sm_ctx *)obj;

	if (s->evt.type == BLE_EVT_BT_CONNECTED && active_conn != NULL) {
		smf_set_state(SMF_CTX(s), &ble_states[BLE_ST_CONN_HANDSHAKE]);
		return SMF_EVENT_HANDLED;
	}
	if (target_mode != WATCH_BLE_MODE_ADV) {
		smf_set_state(SMF_CTX(s), target_disconnected_state_locked());
		return SMF_EVENT_HANDLED;
	}
	if (s->evt.type == BLE_EVT_BT_CONNECT_ERR) {
		smf_set_state(SMF_CTX(s), target_disconnected_state_locked());
		return SMF_EVENT_HANDLED;
	}
	return SMF_EVENT_HANDLED;
}

static void st_advertising_exit(void *obj)
{
	ARG_UNUSED(obj);
	(void)k_work_cancel_delayable(&ble_adv_slowdown_work);
	(void)k_work_cancel_delayable(&ble_adv_retry_work);
	adv_retry_count = 0U;
	if (adv_running) {
		(void)bt_le_adv_stop();
		adv_running = false;
	}
}

/* --- 4a. BLE_ST_ADV_FAST (Child of BLE_ST_ADVERTISING) --- */
static void st_adv_fast_entry(void *obj)
{
	ARG_UNUSED(obj);
	if (!ensure_controller_enabled_locked()) {
		cur_state = WATCH_BLE_STATE_OFF;
		publish_ble_if_changed_locked(false);
		return;
	}
	if (adv_running && active_adv_gear != BLE_GEAR_FAST) {
		(void)bt_le_adv_stop();
		adv_running = false;
	}
	int err = adv_running ? 0 : start_adv_with_gear(BLE_GEAR_FAST);

	if (err == 0) {
		adv_retry_count = 0U;
		cur_state = WATCH_BLE_STATE_ADVERTISING;
		schedule_adv_boost_timer_if_needed_locked();
	} else {
		cur_state = WATCH_BLE_STATE_ON;
		printk("[BLE][ERR] bt_le_adv_start(fast) failed (%d) (retry %u/12)\n",
		       err, (unsigned int)adv_retry_count);
		ble_sm_post_event(BLE_EVT_ADV_START_ERR, 0U);
	}
	publish_ble_if_changed_locked(false);
}

static enum smf_state_result st_adv_fast_run(void *obj)
{
	struct ble_sm_ctx *s = (struct ble_sm_ctx *)obj;

	if (s->evt.type == BLE_EVT_ADV_START_ERR) {
		smf_set_state(SMF_CTX(s), &ble_states[BLE_ST_ADV_BACKOFF]);
		return SMF_EVENT_HANDLED;
	}
	if (target_mode == WATCH_BLE_MODE_ADV &&
	    s->evt.type != BLE_EVT_BT_CONNECTED &&
	    s->evt.type != BLE_EVT_BT_CONNECT_ERR) {
		if (!should_use_fast_adv_locked()) {
			smf_set_state(SMF_CTX(s), &ble_states[BLE_ST_ADV_SLOW]);
			return SMF_EVENT_HANDLED;
		}
		schedule_adv_boost_timer_if_needed_locked();
	}
	return SMF_EVENT_PROPAGATE;
}

static void st_adv_fast_exit(void *obj)
{
	ARG_UNUSED(obj);
	(void)k_work_cancel_delayable(&ble_adv_slowdown_work);
}

/* --- 4b. BLE_ST_ADV_SLOW (Child of BLE_ST_ADVERTISING) --- */
static void st_adv_slow_entry(void *obj)
{
	ARG_UNUSED(obj);
	if (!ensure_controller_enabled_locked()) {
		cur_state = WATCH_BLE_STATE_OFF;
		publish_ble_if_changed_locked(false);
		return;
	}
	enum ble_power_gear slow_gear = (want_gear == BLE_GEAR_NIGHT)
		? BLE_GEAR_NIGHT : BLE_GEAR_BATTERY;

	if (adv_running && active_adv_gear != slow_gear) {
		(void)bt_le_adv_stop();
		adv_running = false;
	}
	int err = adv_running ? 0 : start_adv_with_gear(slow_gear);

	if (err == 0) {
		adv_retry_count = 0U;
		cur_state = WATCH_BLE_STATE_ADVERTISING;
	} else {
		cur_state = WATCH_BLE_STATE_ON;
		printk("[BLE][ERR] bt_le_adv_start(slow) failed (%d) (retry %u/12)\n",
		       err, (unsigned int)adv_retry_count);
		ble_sm_post_event(BLE_EVT_ADV_START_ERR, 0U);
	}
	publish_ble_if_changed_locked(false);
}

static enum smf_state_result st_adv_slow_run(void *obj)
{
	struct ble_sm_ctx *s = (struct ble_sm_ctx *)obj;

	if (s->evt.type == BLE_EVT_ADV_START_ERR) {
		smf_set_state(SMF_CTX(s), &ble_states[BLE_ST_ADV_BACKOFF]);
		return SMF_EVENT_HANDLED;
	}
	if (target_mode == WATCH_BLE_MODE_ADV &&
	    s->evt.type != BLE_EVT_BT_CONNECTED &&
	    s->evt.type != BLE_EVT_BT_CONNECT_ERR) {
		if (should_use_fast_adv_locked()) {
			smf_set_state(SMF_CTX(s), &ble_states[BLE_ST_ADV_FAST]);
			return SMF_EVENT_HANDLED;
		}
		enum ble_power_gear slow_gear = (want_gear == BLE_GEAR_NIGHT)
			? BLE_GEAR_NIGHT : BLE_GEAR_BATTERY;

		if (s->evt.type == BLE_EVT_GEAR_CHANGED && active_adv_gear != slow_gear) {
			if (adv_running) {
				(void)bt_le_adv_stop();
				adv_running = false;
			}
			int err = start_adv_with_gear(slow_gear);

			if (err != 0) {
				cur_state = WATCH_BLE_STATE_ON;
				ble_sm_post_event(BLE_EVT_ADV_START_ERR, 0U);
			}
			publish_ble_if_changed_locked(false);
			return SMF_EVENT_HANDLED;
		}
	}
	return SMF_EVENT_PROPAGATE;
}

/* --- 4c. BLE_ST_ADV_BACKOFF (Child of BLE_ST_ADVERTISING) --- */
static void st_adv_backoff_entry(void *obj)
{
	ARG_UNUSED(obj);
	cur_state = WATCH_BLE_STATE_ON;
	if (adv_retry_count < 12U) {
		adv_retry_count++;
		(void)k_work_reschedule(&ble_adv_retry_work, K_MSEC(250));
	}
	publish_ble_if_changed_locked(false);
}

static enum smf_state_result st_adv_backoff_run(void *obj)
{
	struct ble_sm_ctx *s = (struct ble_sm_ctx *)obj;

	if (target_mode == WATCH_BLE_MODE_ADV &&
	    (s->evt.type == BLE_EVT_ADV_RETRY_TIMER || s->evt.type == BLE_EVT_TARGET_MODE)) {
		smf_set_state(SMF_CTX(s),
			      &ble_states[should_use_fast_adv_locked() ? BLE_ST_ADV_FAST
								       : BLE_ST_ADV_SLOW]);
		return SMF_EVENT_HANDLED;
	}
	return SMF_EVENT_PROPAGATE;
}

static void st_adv_backoff_exit(void *obj)
{
	ARG_UNUSED(obj);
	(void)k_work_cancel_delayable(&ble_adv_retry_work);
}

/* --- 5. BLE_ST_CONNECTED (Parent of HANDSHAKE, PAIRING_PIN, SECURED, DISCONNECTING) --- */
static void st_connected_entry(void *obj)
{
	ARG_UNUSED(obj);
	adv_running = false;
	adv_retry_count = 0U;
	cur_state = WATCH_BLE_STATE_CONNECTED;
	conn_count_total++;
	conn_start_uptime_ms = k_uptime_get();

	if (active_conn != NULL) {
		refresh_conn_info_locked(active_conn);
		update_conn_gear(active_conn, want_gear);
	}
	publish_ble_if_changed_locked(false);

	/* Take initial RSSI sample on connect */
	(void)k_work_reschedule(&ble_rssi_work, K_MSEC(100));

	/* If user switched mode to ON or OFF right as connection completed, disconnect cleanly */
	if (target_mode != WATCH_BLE_MODE_ADV) {
		ble_sm_post_event(BLE_EVT_TARGET_MODE, 0U);
	}
}

static enum smf_state_result st_connected_run(void *obj)
{
	struct ble_sm_ctx *s = (struct ble_sm_ctx *)obj;

	if (s->evt.type == BLE_EVT_BT_DISCONNECTED || active_conn == NULL) {
		smf_set_state(SMF_CTX(s), target_disconnected_state_locked());
		return SMF_EVENT_HANDLED;
	}
	if (target_mode != WATCH_BLE_MODE_ADV) {
		smf_set_state(SMF_CTX(s), &ble_states[BLE_ST_CONN_DISCONNECTING]);
		return SMF_EVENT_HANDLED;
	}
	if (s->evt.type == BLE_EVT_GEAR_CHANGED && active_conn != NULL) {
		update_conn_gear(active_conn, want_gear);
		publish_ble_if_changed_locked(false);
		return SMF_EVENT_HANDLED;
	}
	if (s->evt.type == BLE_EVT_SECURITY_RETRY && active_conn != NULL) {
		const bt_addr_le_t *dst = bt_conn_get_dst(active_conn);

		if (dst != NULL) {
			printk("[BLE][SMP] Key missing or unauthenticated (%u); clearing bond and requesting L3 PIN pairing\n",
			       (unsigned int)s->evt.param);
			(void)bt_unpair(BT_ID_DEFAULT, dst);
			(void)bt_conn_set_security(active_conn, BT_SECURITY_L3);
		}
		return SMF_EVENT_HANDLED;
	}
	return SMF_EVENT_HANDLED;
}

static void st_connected_exit(void *obj)
{
	ARG_UNUSED(obj);
	(void)k_work_cancel_delayable(&hasio_log_sync_work);
	(void)k_work_cancel_delayable(&ble_disc_watchdog_work);
	tsync_reset_locked();
	dismiss_pairing_pin_popup_if_active();
	media_app_clear();

	if (active_conn != NULL) {
		bt_conn_unref(active_conn);
		active_conn = NULL;
	}
	hasio_log_notify_en = false;
	hasio_tsync_notify_en = false;
	log_sync_active = false;
	log_sync_needs_init = false;
	cur_rssi_dbm = -127;
	conn_interval_1p25ms = 0U;
	conn_latency = 0U;
	conn_timeout_10ms = 0U;
	if (!debug_fast_poll) {
		(void)k_work_cancel_delayable(&ble_rssi_work);
	}
	adv_running = false;
	adv_retry_count = 0U;
	if (target_mode == WATCH_BLE_MODE_ADV) {
		/* Burst fast advertising (100..150 ms) for 30 s to reconnect quickly */
		adv_boost_until_ms = k_uptime_get() + 30000LL;
	}
}

/* --- 5a. BLE_ST_CONN_HANDSHAKE (Child of BLE_ST_CONNECTED) --- */
static void st_conn_handshake_entry(void *obj)
{
	ARG_UNUSED(obj);
	if (active_conn != NULL && bt_conn_get_security(active_conn) >= BT_SECURITY_L2) {
		ble_sm_post_event(BLE_EVT_SECURITY_OK,
				  (uint32_t)bt_conn_get_security(active_conn));
	}
}

static enum smf_state_result st_conn_handshake_run(void *obj)
{
	struct ble_sm_ctx *s = (struct ble_sm_ctx *)obj;

	if (s->evt.type == BLE_EVT_AUTH_PIN_DISPLAY) {
		smf_set_state(SMF_CTX(s), &ble_states[BLE_ST_CONN_PAIRING_PIN]);
		return SMF_EVENT_HANDLED;
	}
	if (s->evt.type == BLE_EVT_SECURITY_OK) {
		smf_set_state(SMF_CTX(s), &ble_states[BLE_ST_CONN_SECURED]);
		return SMF_EVENT_HANDLED;
	}
	return SMF_EVENT_PROPAGATE;
}

/* --- 5b. BLE_ST_CONN_PAIRING_PIN (Child of BLE_ST_CONNECTED) --- */
static void st_conn_pairing_pin_entry(void *obj)
{
	struct ble_sm_ctx *s = (struct ble_sm_ctx *)obj;

	pairing_pin_popup_active = true;
	notif_popup_show_pairing_pin(s->pending_passkey);
	(void)zbus_chan_notify(&chan_time, K_NO_WAIT);
}

static enum smf_state_result st_conn_pairing_pin_run(void *obj)
{
	struct ble_sm_ctx *s = (struct ble_sm_ctx *)obj;

	if (s->evt.type == BLE_EVT_AUTH_PIN_DISPLAY) {
		pairing_pin_popup_active = true;
		notif_popup_show_pairing_pin(s->pending_passkey);
		(void)zbus_chan_notify(&chan_time, K_NO_WAIT);
		return SMF_EVENT_HANDLED;
	}
	if (s->evt.type == BLE_EVT_SECURITY_OK) {
		smf_set_state(SMF_CTX(s), &ble_states[BLE_ST_CONN_SECURED]);
		return SMF_EVENT_HANDLED;
	}
	if (s->evt.type == BLE_EVT_AUTH_CANCEL || s->evt.type == BLE_EVT_SECURITY_FAIL) {
		smf_set_state(SMF_CTX(s), &ble_states[BLE_ST_CONN_HANDSHAKE]);
		return SMF_EVENT_HANDLED;
	}
	return SMF_EVENT_PROPAGATE;
}

static void st_conn_pairing_pin_exit(void *obj)
{
	ARG_UNUSED(obj);
	dismiss_pairing_pin_popup_if_active();
}

/* --- 5c. BLE_ST_CONN_SECURED (Child of BLE_ST_CONNECTED) --- */
static void st_conn_secured_entry(void *obj)
{
	ARG_UNUSED(obj);
	if (hasio_log_notify_en && log_sync_active) {
		(void)k_work_reschedule(&hasio_log_sync_work, K_MSEC(15));
	}
}

static enum smf_state_result st_conn_secured_run(void *obj)
{
	struct ble_sm_ctx *s = (struct ble_sm_ctx *)obj;

	if (s->evt.type == BLE_EVT_AUTH_PIN_DISPLAY) {
		smf_set_state(SMF_CTX(s), &ble_states[BLE_ST_CONN_PAIRING_PIN]);
		return SMF_EVENT_HANDLED;
	}
	return SMF_EVENT_PROPAGATE;
}

static void st_conn_secured_exit(void *obj)
{
	ARG_UNUSED(obj);
	(void)k_work_cancel_delayable(&hasio_log_sync_work);
}

/* --- 5d. BLE_ST_CONN_DISCONNECTING (Child of BLE_ST_CONNECTED) --- */
static void st_conn_disconnecting_entry(void *obj)
{
	ARG_UNUSED(obj);
	tsync_reset_locked();
	if (active_conn != NULL) {
		(void)bt_conn_disconnect(active_conn, BT_HCI_ERR_REMOTE_USER_TERM_CONN);
	}
	(void)k_work_reschedule(&ble_disc_watchdog_work, K_MSEC(3000));
}

static enum smf_state_result st_conn_disconnecting_run(void *obj)
{
	struct ble_sm_ctx *s = (struct ble_sm_ctx *)obj;

	if (s->evt.type == BLE_EVT_BT_DISCONNECTED ||
	    s->evt.type == BLE_EVT_DISC_TIMEOUT ||
	    active_conn == NULL) {
		smf_set_state(SMF_CTX(s), target_disconnected_state_locked());
	}
	return SMF_EVENT_HANDLED;
}

static void st_conn_disconnecting_exit(void *obj)
{
	ARG_UNUSED(obj);
	(void)k_work_cancel_delayable(&ble_disc_watchdog_work);
}

static const struct smf_state ble_states[BLE_ST_COUNT] = {
	[BLE_ST_BOOT_INIT] = SMF_CREATE_STATE(
		st_boot_init_entry, st_boot_init_run, NULL, NULL, NULL),
	[BLE_ST_DISABLED] = SMF_CREATE_STATE(
		st_disabled_entry, st_disabled_run, NULL, NULL, NULL),
	[BLE_ST_STANDBY] = SMF_CREATE_STATE(
		st_standby_entry, st_standby_run, NULL, NULL, NULL),
	[BLE_ST_ADVERTISING] = SMF_CREATE_STATE(
		st_advertising_entry, st_advertising_run, st_advertising_exit, NULL, NULL),
	[BLE_ST_ADV_FAST] = SMF_CREATE_STATE(
		st_adv_fast_entry, st_adv_fast_run, st_adv_fast_exit,
		&ble_states[BLE_ST_ADVERTISING], NULL),
	[BLE_ST_ADV_SLOW] = SMF_CREATE_STATE(
		st_adv_slow_entry, st_adv_slow_run, NULL,
		&ble_states[BLE_ST_ADVERTISING], NULL),
	[BLE_ST_ADV_BACKOFF] = SMF_CREATE_STATE(
		st_adv_backoff_entry, st_adv_backoff_run, st_adv_backoff_exit,
		&ble_states[BLE_ST_ADVERTISING], NULL),
	[BLE_ST_CONNECTED] = SMF_CREATE_STATE(
		st_connected_entry, st_connected_run, st_connected_exit, NULL, NULL),
	[BLE_ST_CONN_HANDSHAKE] = SMF_CREATE_STATE(
		st_conn_handshake_entry, st_conn_handshake_run, NULL,
		&ble_states[BLE_ST_CONNECTED], NULL),
	[BLE_ST_CONN_PAIRING_PIN] = SMF_CREATE_STATE(
		st_conn_pairing_pin_entry, st_conn_pairing_pin_run, st_conn_pairing_pin_exit,
		&ble_states[BLE_ST_CONNECTED], NULL),
	[BLE_ST_CONN_SECURED] = SMF_CREATE_STATE(
		st_conn_secured_entry, st_conn_secured_run, st_conn_secured_exit,
		&ble_states[BLE_ST_CONNECTED], NULL),
	[BLE_ST_CONN_DISCONNECTING] = SMF_CREATE_STATE(
		st_conn_disconnecting_entry, st_conn_disconnecting_run, st_conn_disconnecting_exit,
		&ble_states[BLE_ST_CONNECTED], NULL),
};

static void ble_sm_work_fn(struct k_work *work)
{
	ARG_UNUSED(work);
	struct ble_sm_event evt;

	while (k_msgq_get(&ble_sm_msgq, &evt, K_NO_WAIT) == 0) {
		(void)k_mutex_lock(&ble_mutex, K_FOREVER);
		ble_sm.evt = evt;
		(void)smf_run_state(SMF_CTX(&ble_sm));
		publish_ble_if_changed_locked(false);
		(void)k_mutex_unlock(&ble_mutex);
	}
}

static void ble_adv_slowdown_work_fn(struct k_work *work)
{
	ARG_UNUSED(work);
	ble_sm_post_event(BLE_EVT_ADV_BOOST_EXPIRED, 0U);
}

static void ble_adv_retry_work_fn(struct k_work *work)
{
	ARG_UNUSED(work);
	ble_sm_post_event(BLE_EVT_ADV_RETRY_TIMER, 0U);
}

static void ble_disc_watchdog_work_fn(struct k_work *work)
{
	ARG_UNUSED(work);
	ble_sm_post_event(BLE_EVT_DISC_TIMEOUT, 0U);
}

/* =========================================================================
 * Zephyr Bluetooth Stack Callbacks (enqueue events onto BLE HSM)
 * Guarded to Peripheral role only so Central HR sensor links stay isolated.
 * ========================================================================= */
static bool is_peripheral_conn(struct bt_conn *conn)
{
	struct bt_conn_info info;

	if (conn == NULL || bt_conn_get_info(conn, &info) != 0) {
		return false;
	}
	return info.role == BT_CONN_ROLE_PERIPHERAL;
}

static void on_bt_le_param_updated(struct bt_conn *conn, uint16_t interval,
				   uint16_t latency, uint16_t timeout)
{
	(void)k_mutex_lock(&ble_mutex, K_FOREVER);
	if (conn != active_conn) {
		(void)k_mutex_unlock(&ble_mutex);
		return;
	}
	conn_interval_1p25ms = interval;
	conn_latency = latency;
	conn_timeout_10ms = timeout;
	bool fast_ui = debug_fast_poll;

	(void)k_mutex_unlock(&ble_mutex);

	if (fast_ui) {
		(void)zbus_chan_notify(&chan_ble, K_MSEC(10));
	}
}

static void on_bt_connected(struct bt_conn *conn, uint8_t err)
{
	if (!is_peripheral_conn(conn)) {
		return;
	}
	if (err != 0U) {
		ble_sm_post_event(BLE_EVT_BT_CONNECT_ERR, err);
		return;
	}

	(void)k_mutex_lock(&ble_mutex, K_FOREVER);
	if (active_conn != NULL) {
		bt_conn_unref(active_conn);
	}
	active_conn = bt_conn_ref(conn);
	adv_running = false;
	(void)k_mutex_unlock(&ble_mutex);

	ble_sm_post_event(BLE_EVT_BT_CONNECTED, 0U);
}

static void on_auth_passkey_display(struct bt_conn *conn, unsigned int passkey)
{
	if (!is_peripheral_conn(conn)) {
		return;
	}
	printk("[BLE][SMP] Passkey display -> %06u\n", passkey);
	(void)k_mutex_lock(&ble_mutex, K_FOREVER);
	ble_sm.pending_passkey = (uint32_t)passkey;
	(void)k_mutex_unlock(&ble_mutex);
	ble_sm_post_event(BLE_EVT_AUTH_PIN_DISPLAY, (uint32_t)passkey);
}

static void on_auth_cancel(struct bt_conn *conn)
{
	if (!is_peripheral_conn(conn)) {
		return;
	}
	printk("[BLE][SMP] Pairing cancelled\n");
	ble_sm_post_event(BLE_EVT_AUTH_CANCEL, 0U);
}

static void on_pairing_complete(struct bt_conn *conn, bool bonded)
{
	if (!is_peripheral_conn(conn)) {
		return;
	}
	printk("[BLE][SMP] Pairing complete (bonded=%u)\n", bonded ? 1U : 0U);
	ble_sm_post_event(BLE_EVT_SECURITY_OK, bonded ? 1U : 0U);
}

static void on_pairing_failed(struct bt_conn *conn, enum bt_security_err reason)
{
	if (!is_peripheral_conn(conn)) {
		return;
	}
	printk("[BLE][SMP] Pairing failed (reason=%d)\n", (int)reason);
	ble_sm_post_event(BLE_EVT_SECURITY_FAIL, (uint32_t)reason);
}

static struct bt_conn_auth_cb watch_auth_cbs = {
	.passkey_display = on_auth_passkey_display,
	.cancel = on_auth_cancel,
};

static struct bt_conn_auth_info_cb watch_auth_info_cbs = {
	.pairing_complete = on_pairing_complete,
	.pairing_failed = on_pairing_failed,
};

static void on_bt_disconnected(struct bt_conn *conn, uint8_t reason)
{
	(void)k_mutex_lock(&ble_mutex, K_FOREVER);
	bool is_phone = (conn != NULL && conn == active_conn);
	(void)k_mutex_unlock(&ble_mutex);

	if (!is_phone) {
		return;
	}
	ble_sm_post_event(BLE_EVT_BT_DISCONNECTED, reason);
}

static void on_bt_security_changed(struct bt_conn *conn, bt_security_t level,
				   enum bt_security_err err)
{
	if (!is_peripheral_conn(conn)) {
		return;
	}
	if (err == BT_SECURITY_ERR_PIN_OR_KEY_MISSING ||
	    err == BT_SECURITY_ERR_AUTH_REQUIREMENT) {
		ble_sm_post_event(BLE_EVT_SECURITY_RETRY, (uint32_t)err);
		return;
	}

	if (err == BT_SECURITY_ERR_SUCCESS && level >= BT_SECURITY_L2) {
		printk("[BLE][SMP] Link encrypted (L%u)\n", (unsigned int)level);
		ble_sm_post_event(BLE_EVT_SECURITY_OK, (uint32_t)level);
	}
}

BT_CONN_CB_DEFINE(watch_bt_conn_cbs) = {
	.connected = on_bt_connected,
	.disconnected = on_bt_disconnected,
	.le_param_updated = on_bt_le_param_updated,
	.security_changed = on_bt_security_changed,
};

int ble_mgr_init(void)
{
	(void)bt_conn_auth_cb_register(&watch_auth_cbs);
	(void)bt_conn_auth_info_cb_register(&watch_auth_info_cbs);

	if (IS_ENABLED(CONFIG_SETTINGS)) {
		uint8_t saved_mode = (uint8_t)WATCH_BLE_MODE_ADV;

		if (settings_load_one(BLE_MODE_SETTINGS_KEY, &saved_mode, sizeof(saved_mode)) ==
		    (ssize_t)sizeof(saved_mode) && saved_mode < (uint8_t)WATCH_BLE_MODE_COUNT) {
			target_mode = (enum watch_ble_mode)saved_mode;
		}
	}

	(void)k_mutex_lock(&ble_mutex, K_FOREVER);
	if (target_mode == WATCH_BLE_MODE_ADV) {
		adv_boost_until_ms = k_uptime_get() + 30000LL;
	}
	smf_set_initial(SMF_CTX(&ble_sm), &ble_states[BLE_ST_BOOT_INIT]);
	publish_ble_if_changed_locked(true);
	(void)k_mutex_unlock(&ble_mutex);

	return 0;
}

void ble_mgr_set_mode(enum watch_ble_mode mode)
{
	if ((unsigned int)mode >= (unsigned int)WATCH_BLE_MODE_COUNT) {
		return;
	}

	(void)k_mutex_lock(&ble_mutex, K_FOREVER);
	target_mode = mode;
	adv_retry_count = 0U;
	if (mode == WATCH_BLE_MODE_ADV) {
		adv_boost_until_ms = k_uptime_get() + 30000LL;
	}
	publish_ble_if_changed_locked(false);
	(void)k_mutex_unlock(&ble_mutex);

	if (IS_ENABLED(CONFIG_SETTINGS)) {
		uint8_t v = (uint8_t)mode;

		(void)settings_save_one(BLE_MODE_SETTINGS_KEY, &v, sizeof(v));
	}

	ble_sm_post_event(BLE_EVT_TARGET_MODE, (uint32_t)mode);
}

void ble_mgr_cycle_mode(void)
{
	/* Cycles: ADV (Advertising/Connected) -> ON (Standby) -> OFF (Radio Off) -> ADV */
	enum watch_ble_mode next = (enum watch_ble_mode)(
		((unsigned int)ble_mgr_get_mode() + 1U) % (unsigned int)WATCH_BLE_MODE_COUNT);

	ble_mgr_set_mode(next);
}

enum watch_ble_mode ble_mgr_get_mode(void)
{
	(void)k_mutex_lock(&ble_mutex, K_FOREVER);
	enum watch_ble_mode m = target_mode;

	(void)k_mutex_unlock(&ble_mutex);
	return m;
}

enum watch_ble_state ble_mgr_get_state(void)
{
	(void)k_mutex_lock(&ble_mutex, K_FOREVER);
	enum watch_ble_state s = cur_state;

	(void)k_mutex_unlock(&ble_mutex);
	return s;
}

void ble_mgr_get_snapshot(struct watch_ble_msg *out)
{
	if (out == NULL) {
		return;
	}
	(void)k_mutex_lock(&ble_mutex, K_FOREVER);
	out->mode = target_mode;
	out->state = cur_state;
	out->fast_gear = (want_gear == BLE_GEAR_FAST);
	out->night_gear = (want_gear == BLE_GEAR_NIGHT);
	(void)k_mutex_unlock(&ble_mutex);
}

bool ble_mgr_is_controller_enabled(void)
{
	(void)k_mutex_lock(&ble_mutex, K_FOREVER);
	bool en = controller_enabled;

	(void)k_mutex_unlock(&ble_mutex);
	return en;
}

int ble_mgr_ensure_enabled_for_central(void)
{
	bool switched_from_off = false;

	(void)k_mutex_lock(&ble_mutex, K_FOREVER);
	if (target_mode == WATCH_BLE_MODE_OFF) {
		target_mode = WATCH_BLE_MODE_ON;
		switched_from_off = true;
	}
	bool ok = ensure_controller_enabled_locked();

	if (ok && switched_from_off) {
		cur_state = WATCH_BLE_STATE_ON;
		publish_ble_if_changed_locked(false);
	}
	(void)k_mutex_unlock(&ble_mutex);

	if (switched_from_off) {
		if (IS_ENABLED(CONFIG_SETTINGS)) {
			uint8_t v = (uint8_t)WATCH_BLE_MODE_ON;

			(void)settings_save_one(BLE_MODE_SETTINGS_KEY, &v, sizeof(v));
		}
		ble_sm_post_event(BLE_EVT_TARGET_MODE, (uint32_t)WATCH_BLE_MODE_ON);
	}

	return ok ? 0 : -EIO;
}

void ble_mgr_get_link_debug(uint16_t span_sec, struct ble_link_debug_state *out)
{
	if (out == NULL) {
		return;
	}
	memset(out, 0, sizeof(*out));
	if (span_sec == 0U) {
		span_sec = 30U;
	}
	out->span_sec = span_sec;

	(void)k_mutex_lock(&ble_mutex, K_FOREVER);
	out->mode = target_mode;
	out->state = cur_state;
	out->fast_gear = (want_gear == BLE_GEAR_FAST);
	out->night_gear = (want_gear == BLE_GEAR_NIGHT);
#if defined(CONFIG_BT_CTLR_TX_PWR_DBM)
	out->tx_pwr_dbm = (int8_t)CONFIG_BT_CTLR_TX_PWR_DBM;
#else
	out->tx_pwr_dbm = 8;
#endif
	out->cur_rssi_dbm = cur_rssi_dbm;
	out->interval_1p25ms = conn_interval_1p25ms;
	out->latency = conn_latency;
	out->timeout_10ms = conn_timeout_10ms;
	out->conn_count = conn_count_total;
	if (cur_state == WATCH_BLE_STATE_CONNECTED && conn_start_uptime_ms > 0) {
		int64_t dt_ms = k_uptime_get() - conn_start_uptime_ms;

		out->conn_duration_s = (dt_ms > 0) ? (uint32_t)(dt_ms / 1000LL) : 0U;
	} else {
		out->conn_duration_s = 0U;
	}
	snprintf(out->peer_addr, sizeof(out->peer_addr), "%s", last_peer_addr);
	out->sample_period_ms = debug_fast_poll ? 500U : 2000U;

	const struct ble_rssi_tier *tr =
		(span_sec <= 30U)  ? &rssi_tiers[0] :
		(span_sec <= 120U) ? &rssi_tiers[1] :
		(span_sec <= 600U) ? &rssi_tiers[2] :
				     &rssi_tiers[3];

	uint8_t out_pts = tr->count;
	uint16_t cov_sec = (out_pts > 1U)
		? (uint16_t)(((uint32_t)(out_pts - 1U) * (uint32_t)tr->slot_sec_x2 + 1U) / 2U)
		: 0U;

	if (cov_sec > span_sec) {
		cov_sec = span_sec;
	}
	out->covered_sec = cov_sec;

	if (out_pts == 0U) {
		out->hist_count = 0U;
		out->min_rssi_dbm = -127;
		out->max_rssi_dbm = -127;
	} else {
		uint8_t start_pos = (uint8_t)((tr->head + BLE_CHART_PTS - out_pts) % BLE_CHART_PTS);
		int8_t lo = 127;
		int8_t hi = -127;

		for (uint8_t i = 0U; i < out_pts; i++) {
			uint8_t idx = (uint8_t)((start_pos + i) % BLE_CHART_PTS);
			int8_t v = tr->ring[idx];

			out->rssi_hist[i] = v;
			if (v > -120) {
				if (v < lo) {
					lo = v;
				}
				if (v > hi) {
					hi = v;
				}
			}
		}
		out->hist_count = out_pts;
		out->min_rssi_dbm = (lo <= hi) ? lo : -127;
		out->max_rssi_dbm = (lo <= hi) ? hi : -127;
	}
	(void)k_mutex_unlock(&ble_mutex);
}

void ble_mgr_set_debug_fast_poll(bool enable)
{
	(void)k_mutex_lock(&ble_mutex, K_FOREVER);
	bool changed = (debug_fast_poll != enable);

	debug_fast_poll = enable;
	(void)k_mutex_unlock(&ble_mutex);

	if (enable) {
		(void)k_work_reschedule(&ble_rssi_work, K_NO_WAIT);
	} else if (changed) {
		(void)k_work_cancel_delayable(&ble_rssi_work);
	}
}

void ble_mgr_poll_rssi_now(void)
{
	(void)k_work_reschedule(&ble_rssi_work, K_NO_WAIT);
}

void ble_mgr_set_power_state(enum watch_power_state pwr_state)
{
	enum ble_power_gear gear = (pwr_state == WATCH_POWER_USB_DOCKED)  ? BLE_GEAR_FAST :
				   (pwr_state == WATCH_POWER_NIGHT_SLEEP) ? BLE_GEAR_NIGHT :
									    BLE_GEAR_BATTERY;

	(void)k_mutex_lock(&ble_mutex, K_FOREVER);
	bool changed = (want_gear != gear);

	want_gear = gear;
	(void)k_mutex_unlock(&ble_mutex);

	if (changed) {
		ble_sm_post_event(BLE_EVT_GEAR_CHANGED, (uint32_t)gear);
	}
}

void ble_mgr_notify_battery_level(uint8_t soc_pct)
{
	if (soc_pct > 100U) {
		soc_pct = 100U;
	}
	(void)k_mutex_lock(&ble_mutex, K_FOREVER);
	bool en = controller_enabled;

	(void)k_mutex_unlock(&ble_mutex);
	if (en) {
		(void)bt_bas_set_battery_level(soc_pct);
	}
}

static void send_hasio_app_cmd(const char *type, const char *action)
{
	if (action == NULL) {
		return;
	}

	(void)k_mutex_lock(&ble_mutex, K_FOREVER);
	struct bt_conn *conn = (active_conn != NULL && hasio_log_notify_en)
		? bt_conn_ref(active_conn)
		: NULL;

	(void)k_mutex_unlock(&ble_mutex);

	if (conn == NULL) {
		return;
	}

	char msg[64];
	uint16_t len = clamp_snprintf_len(
		snprintf(msg, sizeof(msg), "{\"type\":\"%s\",\"cmd\":\"%s\"}", type, action),
		sizeof(msg));

	if (len > 0U) {
		(void)bt_gatt_notify(conn, HASIO_ATTR_LOG, msg, len);
	}
	bt_conn_unref(conn);
}

void ble_mgr_send_media_cmd(const char *action)
{
	send_hasio_app_cmd("media_cmd", action);
}

void ble_mgr_send_weather_cmd(const char *action)
{
	send_hasio_app_cmd("weather_cmd", action);
}

const char *ble_mgr_state_short_str(enum watch_ble_state state)
{
	switch (state) {
	case WATCH_BLE_STATE_CONNECTED:
		return "CON";
	case WATCH_BLE_STATE_ADVERTISING:
		return "ADV";
	case WATCH_BLE_STATE_ON:
		return "ON";
	case WATCH_BLE_STATE_OFF:
	default:
		return "OFF";
	}
}

const char *ble_mgr_mode_str(enum watch_ble_mode mode)
{
	switch (mode) {
	case WATCH_BLE_MODE_ADV:
		return "ADV";
	case WATCH_BLE_MODE_ON:
		return "ON";
	case WATCH_BLE_MODE_OFF:
	default:
		return "OFF";
	}
}
