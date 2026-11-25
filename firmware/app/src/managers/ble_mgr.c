/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Bluetooth LE 5.4 Status, Two-Gear Power Manager & Standard Current Time Service (CTS 0x1805)
 *
 * States published on `chan_ble`:
 *   - WATCH_BLE_STATE_OFF         : Radio disabled (`bt_disable()` / `sdc_disable()`, 0 uA)
 *   - WATCH_BLE_STATE_ON          : Host & Controller enabled, non-advertising standby
 *   - WATCH_BLE_STATE_ADVERTISING : Connectable BLE 5.4 advertising ("SW-rev13" + BAS + CTS)
 *   - WATCH_BLE_STATE_CONNECTED   : Central connected (2-gear conn params: USB vs Battery)
 *
 * Current Time Service (0x1805 / 0x2A2B) works in BOTH directions for nRF Connect / iOS:
 *   1. GATT Server (Read/Write): Write 10-byte CTS directly from nRF Connect to set watch time.
 *   2. GATT Client (Auto-Read): On connect, discovers peer's 0x2A2B (e.g. nRF Connect's built-in
 *      CTS GATT Server or iOS) and automatically syncs the watch's clock!
 */

#include "managers/ble_mgr.h"
#include "managers/feedback_mgr.h"
#include "managers/flash_log.h"
#include "managers/power_mgr.h"
#include "managers/sensor_mgr.h"
#include "managers/time_mgr.h"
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
		      BT_UUID_16_ENCODE(BT_UUID_BAS_VAL),
		      BT_UUID_16_ENCODE(BT_UUID_CTS_VAL)),
	BT_DATA(BT_DATA_NAME_COMPLETE, CONFIG_BT_DEVICE_NAME,
		sizeof(CONFIG_BT_DEVICE_NAME) - 1U),
};

static K_MUTEX_DEFINE(ble_mutex);
static struct bt_conn *active_conn;
static bool controller_enabled;
static bool bt_settings_loaded;
static bool adv_running;
static bool active_adv_fast;
static bool want_fast_gear;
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
static void cts_client_work_fn(struct k_work *work);
static K_WORK_DEFINE(ble_sm_work, ble_sm_work_fn);
static K_WORK_DELAYABLE_DEFINE(ble_adv_slowdown_work, ble_adv_slowdown_work_fn);
static K_WORK_DELAYABLE_DEFINE(ble_adv_retry_work, ble_adv_retry_work_fn);
static K_WORK_DELAYABLE_DEFINE(ble_disc_watchdog_work, ble_disc_watchdog_work_fn);
static K_WORK_DELAYABLE_DEFINE(ble_rssi_work, ble_rssi_work_fn);
static K_WORK_DELAYABLE_DEFINE(cts_client_work, cts_client_work_fn);

/* =========================================================================
 * Standard Bluetooth SIG Current Time Service (0x1805 / 0x2A2B)
 * ========================================================================= */
static int apply_cts_payload(const uint8_t *data, uint16_t len)
{
	if (data == NULL || len < 7U) {
		return -EINVAL;
	}
	uint16_t year = sys_get_le16(&data[0]);
	uint8_t month = data[2];
	uint8_t mday  = data[3];
	uint8_t hour  = data[4];
	uint8_t min   = data[5];
	uint8_t sec   = data[6];
	/* Optional byte 8 is CTS Fractions256 (1/256 s steps -> ~3.9 ms resolution) */
	uint16_t msec = (len >= 9U) ? (uint16_t)(((uint32_t)data[8] * 1000U + 128U) / 256U) : 0U;

	if (msec > 999U) {
		msec = 999U;
	}

	int err = time_mgr_set_datetime_ms_src(year, month, mday, hour, min, sec, msec,
					       WATCH_TIME_SRC_BLE);

	if (err == 0) {
		int16_t tz_m = time_mgr_get_tz_offset_min();

		printk("[BLE][CTS] Synced local -> %04u-%02u-%02u %02u:%02u:%02u.%03u (tz=%+d min, utc=%u)\n",
		       year, month, mday, hour, min, sec, msec, (int)tz_m,
		       (unsigned int)time_mgr_get_unix_sec());
	}
	return err;
}

static int apply_lti_payload(const uint8_t *data, uint16_t len)
{
	if (data == NULL || len < 2U) {
		return -EINVAL;
	}
	int8_t tz_15m = (int8_t)data[0];
	uint8_t dst_15m = data[1];
	int err = time_mgr_set_local_time_info(tz_15m, dst_15m);

	if (err == 0) {
		printk("[BLE][CTS] Local Time Info (0x2A0F) -> tz=%+d min (raw tz=%d dst=%u)\n",
		       (int)time_mgr_get_tz_offset_min(), (int)tz_15m, (unsigned int)dst_15m);
	}
	return err;
}

static ssize_t cts_read_cb(struct bt_conn *conn, const struct bt_gatt_attr *attr,
			   void *buf, uint16_t len, uint16_t offset)
{
	struct watch_time_msg tm;
	uint8_t cts[10] = { 0 };

	time_mgr_get_now(&tm);
	sys_put_le16(tm.year, &cts[0]);
	cts[2] = tm.month;
	cts[3] = tm.mday;
	cts[4] = tm.hour;
	cts[5] = tm.min;
	cts[6] = tm.sec;
	/* CTS day_of_week: 1=Mon..7=Sun (time_mgr wday: 0=Sun..6=Sat) */
	cts[7] = (tm.wday == 0U) ? 7U : tm.wday;
	uint32_t rem_ms = (uint32_t)(time_mgr_get_utc_epoch_ms() % 1000LL);

	cts[8] = (uint8_t)CLAMP((rem_ms * 256U) / 1000U, 0U, 255U); /* fractions256 */
	cts[9] = 0U; /* adjust_reason */

	return bt_gatt_attr_read(conn, attr, buf, len, offset, cts, sizeof(cts));
}

static ssize_t cts_write_cb(struct bt_conn *conn, const struct bt_gatt_attr *attr,
			    const void *buf, uint16_t len, uint16_t offset, uint8_t flags)
{
	ARG_UNUSED(conn);
	ARG_UNUSED(attr);
	ARG_UNUSED(flags);

	if (offset != 0U || len < 7U) {
		return BT_GATT_ERR(BT_ATT_ERR_INVALID_ATTRIBUTE_LEN);
	}
	if (apply_cts_payload((const uint8_t *)buf, len) != 0) {
		return BT_GATT_ERR(BT_ATT_ERR_VALUE_NOT_ALLOWED);
	}
	/* Companion app pushed CTS directly; cancel fallback GATT client discovery */
	(void)k_work_cancel_delayable(&cts_client_work);
	return len;
}

static ssize_t lti_read_cb(struct bt_conn *conn, const struct bt_gatt_attr *attr,
			   void *buf, uint16_t len, uint16_t offset)
{
	int8_t tz_15m = 0;
	uint8_t dst_15m = 0U;

	time_mgr_get_local_time_info(&tz_15m, &dst_15m);
	uint8_t lti[2] = { (uint8_t)tz_15m, dst_15m };

	return bt_gatt_attr_read(conn, attr, buf, len, offset, lti, sizeof(lti));
}

static ssize_t lti_write_cb(struct bt_conn *conn, const struct bt_gatt_attr *attr,
			    const void *buf, uint16_t len, uint16_t offset, uint8_t flags)
{
	ARG_UNUSED(conn);
	ARG_UNUSED(attr);
	ARG_UNUSED(flags);

	if (offset != 0U || len != 2U) {
		return BT_GATT_ERR(BT_ATT_ERR_INVALID_ATTRIBUTE_LEN);
	}
	if (apply_lti_payload((const uint8_t *)buf, len) != 0) {
		return BT_GATT_ERR(BT_ATT_ERR_VALUE_NOT_ALLOWED);
	}
	(void)k_work_cancel_delayable(&cts_client_work);
	return len;
}

BT_GATT_SERVICE_DEFINE(watch_cts_svc,
	BT_GATT_PRIMARY_SERVICE(BT_UUID_CTS),
	BT_GATT_CHARACTERISTIC(BT_UUID_CTS_CURRENT_TIME,
			       BT_GATT_CHRC_READ | BT_GATT_CHRC_WRITE,
			       BT_GATT_PERM_READ | BT_GATT_PERM_WRITE_AUTHEN,
			       cts_read_cb, cts_write_cb, NULL),
	BT_GATT_CHARACTERISTIC(BT_UUID_DECLARE_16(BT_UUID_GATT_LTI_VAL),
			       BT_GATT_CHRC_READ | BT_GATT_CHRC_WRITE,
			       BT_GATT_PERM_READ | BT_GATT_PERM_WRITE_AUTHEN,
			       lti_read_cb, lti_write_cb, NULL),
);

/* =========================================================================
 * Hasio Companion GATT Service ("HASIO\x01REV13HALFR")
 *   Service UUID : 48415349-4F01-5245-5631-3348414C4652
 *   1. Live Telemetry (Read + Notify)   : 48415349-4F02-5245-5631-3348414C4652
 *   2. Hasio Command  (Write / WriteNR) : 48415349-4F03-5245-5631-3348414C4652
 *   3. Log Sync Stream(Notify)          : 48415349-4F04-5245-5631-3348414C4652
 * ========================================================================= */
#define HASIO_SVC_UUID_VAL \
	BT_UUID_128_ENCODE(0x48415349, 0x4F01, 0x5245, 0x5631, 0x3348414C4652)
#define HASIO_TELEM_CHRC_UUID_VAL \
	BT_UUID_128_ENCODE(0x48415349, 0x4F02, 0x5245, 0x5631, 0x3348414C4652)
#define HASIO_CMD_CHRC_UUID_VAL \
	BT_UUID_128_ENCODE(0x48415349, 0x4F03, 0x5245, 0x5631, 0x3348414C4652)
#define HASIO_LOG_CHRC_UUID_VAL \
	BT_UUID_128_ENCODE(0x48415349, 0x4F04, 0x5245, 0x5631, 0x3348414C4652)

static struct bt_uuid_128 hasio_svc_uuid   = BT_UUID_INIT_128(HASIO_SVC_UUID_VAL);
static struct bt_uuid_128 hasio_telem_uuid = BT_UUID_INIT_128(HASIO_TELEM_CHRC_UUID_VAL);
static struct bt_uuid_128 hasio_cmd_uuid   = BT_UUID_INIT_128(HASIO_CMD_CHRC_UUID_VAL);
static struct bt_uuid_128 hasio_log_uuid   = BT_UUID_INIT_128(HASIO_LOG_CHRC_UUID_VAL);

static bool hasio_telem_notify_en;
static bool hasio_log_notify_en;
static bool log_sync_active;
static bool log_sync_needs_init;
static bool pairing_pin_popup_active;
static uint32_t log_sync_min_seq;
static uint32_t log_sync_file_idx;
static uint32_t log_sync_file_offset;
static uint32_t log_sync_sent_count;

static void hasio_telem_work_fn(struct k_work *work);
static void hasio_log_sync_work_fn(struct k_work *work);
static void refresh_conn_info_locked(struct bt_conn *conn);
static bool read_conn_rssi_hci(struct bt_conn *conn, int8_t *rssi_out);
static K_WORK_DELAYABLE_DEFINE(hasio_telem_work, hasio_telem_work_fn);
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
	char json[220];
	int n = format_hasio_live_telemetry(json, sizeof(json));

	return bt_gatt_attr_read(conn, attr, buf, len, offset, json, (uint16_t)n);
}

static void hasio_telem_ccc_changed(const struct bt_gatt_attr *attr, uint16_t value)
{
	ARG_UNUSED(attr);
	(void)k_mutex_lock(&ble_mutex, K_FOREVER);
	hasio_telem_notify_en = (value == BT_GATT_CCC_NOTIFY);
	bool en = hasio_telem_notify_en;

	(void)k_mutex_unlock(&ble_mutex);

	if (en) {
		(void)k_work_reschedule(&hasio_telem_work, K_MSEC(50));
	} else {
		(void)k_work_cancel_delayable(&hasio_telem_work);
	}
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

static ssize_t hasio_cmd_write_cb(struct bt_conn *conn, const struct bt_gatt_attr *attr,
				  const void *buf, uint16_t len, uint16_t offset, uint8_t flags);

BT_GATT_SERVICE_DEFINE(hasio_companion_svc,
	BT_GATT_PRIMARY_SERVICE(&hasio_svc_uuid),
	BT_GATT_CHARACTERISTIC(&hasio_telem_uuid.uuid,
			       BT_GATT_CHRC_READ | BT_GATT_CHRC_NOTIFY,
			       BT_GATT_PERM_READ_AUTHEN,
			       hasio_telem_read_cb, NULL, NULL),
	BT_GATT_CCC(hasio_telem_ccc_changed,
		    BT_GATT_PERM_READ_AUTHEN | BT_GATT_PERM_WRITE_AUTHEN),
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
);

#define HASIO_ATTR_TELEM (&hasio_companion_svc.attrs[1])
#define HASIO_ATTR_LOG   (&hasio_companion_svc.attrs[6])

static void hasio_telem_work_fn(struct k_work *work)
{
	ARG_UNUSED(work);

	(void)k_mutex_lock(&ble_mutex, K_FOREVER);
	struct bt_conn *conn = (active_conn != NULL) ? bt_conn_ref(active_conn) : NULL;
	bool notify_en = hasio_telem_notify_en;

	if (conn != NULL && notify_en) {
		refresh_conn_info_locked(conn);
	}
	(void)k_mutex_unlock(&ble_mutex);

	if (conn == NULL || !notify_en) {
		if (conn != NULL) {
			bt_conn_unref(conn);
		}
		return;
	}

	char json[220];
	int n = format_hasio_live_telemetry(json, sizeof(json));

	if (n > 0) {
		(void)bt_gatt_notify(conn, HASIO_ATTR_TELEM, json, (uint16_t)n);
	}
	bt_conn_unref(conn);

	(void)k_mutex_lock(&ble_mutex, K_FOREVER);
	bool still_en = hasio_telem_notify_en;
	bool fast_poll = debug_fast_poll;

	(void)k_mutex_unlock(&ble_mutex);

	if (still_en) {
		if (!fast_poll) {
			/* Refresh cached RSSI once per minute alongside the 60s telemetry tick */
			(void)k_work_reschedule(&ble_rssi_work, K_MSEC(50));
		}
		(void)k_work_reschedule(&hasio_telem_work, K_SECONDS(60));
	}
}

static void hasio_log_sync_work_fn(struct k_work *work)
{
	ARG_UNUSED(work);

	(void)k_mutex_lock(&ble_mutex, K_FOREVER);
	struct bt_conn *conn = (active_conn != NULL) ? bt_conn_ref(active_conn) : NULL;
	bool can_sync = (conn != NULL && hasio_log_notify_en && log_sync_active);
	bool needs_init = log_sync_needs_init;
	uint32_t min_seq = log_sync_min_seq;

	if (!can_sync) {
		log_sync_active = false;
		log_sync_needs_init = false;
	} else if (needs_init) {
		log_sync_needs_init = false;
		log_sync_sent_count = 0U;
	}
	(void)k_mutex_unlock(&ble_mutex);

	if (!can_sync) {
		if (conn != NULL) {
			bt_conn_unref(conn);
		}
		return;
	}

	if (needs_init) {
		(void)flash_log_flush();
		flash_log_find_sync_start(min_seq,
					  &log_sync_file_idx,
					  &log_sync_file_offset);
		struct flash_log_info fl_start;

		flash_log_get_info(&fl_start);
		char start_msg[96];
		uint16_t sn = clamp_snprintf_len(
			snprintf(start_msg, sizeof(start_msg),
				 "{\"type\":\"sync_start\",\"min_seq\":%u,\"next_seq\":%u,\"boot\":%u}",
				 (unsigned int)min_seq,
				 (unsigned int)fl_start.next_seq,
				 (unsigned int)fl_start.boot_id),
			sizeof(start_msg));
		if (sn > 0U) {
			(void)bt_gatt_notify(conn, HASIO_ATTR_LOG, start_msg, sn);
		}
		printk("[BLE][HASIO] Starting log sync from seq >= %u (file=%u, off=%u)\n",
		       (unsigned int)min_seq,
		       (unsigned int)log_sync_file_idx,
		       (unsigned int)log_sync_file_offset);
	}

	char line[240];
	uint32_t seq = 0U;
	int pushed = 0;
	int scanned = 0;

	/* Stream up to 2 lines per work tick so BLE TX buffers never overflow */
	while (pushed < 2 && scanned < 24) {
		uint32_t prev_off = log_sync_file_offset;
		int len = flash_log_read_next_line(log_sync_file_idx, &log_sync_file_offset,
						   line, sizeof(line), &seq);
		scanned++;

		if (len <= 0) {
			struct flash_log_info fl;

			flash_log_get_info(&fl);
			if (log_sync_file_idx < fl.active_file_idx) {
				log_sync_file_idx++;
				log_sync_file_offset = 0U;
				continue;
			}

			/* Reached EOF on active log file -> send sync_done summary */
			char eof_msg[96];
			uint16_t en = clamp_snprintf_len(
				snprintf(eof_msg, sizeof(eof_msg),
					 "{\"type\":\"sync_done\",\"sent\":%u,\"next_seq\":%u,\"boot\":%u}",
					 (unsigned int)log_sync_sent_count,
					 (unsigned int)fl.next_seq,
					 (unsigned int)fl.boot_id),
				sizeof(eof_msg));

			if (en > 0U) {
				int eof_err = bt_gatt_notify(conn, HASIO_ATTR_LOG, eof_msg, en);

				if (eof_err == -ENOMEM || eof_err == -EAGAIN) {
					/* TX queue full; retry sending sync_done on next tick */
					break;
				}
			}
			(void)k_mutex_lock(&ble_mutex, K_FOREVER);
			log_sync_active = false;
			(void)k_mutex_unlock(&ble_mutex);
			bt_conn_unref(conn);
			return;
		}

		if (seq < min_seq) {
			continue;
		}

		int err = bt_gatt_notify(conn, HASIO_ATTR_LOG, line, (uint16_t)len);

		if (err == -ENOMEM || err == -EAGAIN) {
			/* Rewind file offset and retry on next work tick */
			log_sync_file_offset = prev_off;
			break;
		}
		log_sync_sent_count++;
		pushed++;
	}

	bt_conn_unref(conn);
	(void)k_mutex_lock(&ble_mutex, K_FOREVER);
	bool still_active = log_sync_active && hasio_log_notify_en;

	(void)k_mutex_unlock(&ble_mutex);
	if (still_active) {
		(void)k_work_reschedule(&hasio_log_sync_work, K_MSEC(15));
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
		(void)k_work_reschedule(&hasio_telem_work, K_MSEC(20));
	} else if (strcmp(cmd, "STOP") == 0) {
		printk("[BLE][HASIO] Stopping Find My Watch / melody\n");
		feedback_mgr_stop_find_my_watch();
		(void)k_work_reschedule(&hasio_telem_work, K_MSEC(20));
	} else if (strcmp(cmd, "NOTIF_CLEAR") == 0) {
		printk("[BLE][HASIO] Dismissing ephemeral notification\n");
		pairing_pin_popup_active = false;
		notif_popup_dismiss();
		(void)zbus_chan_notify(&chan_time, K_NO_WAIT);
		(void)k_work_reschedule(&hasio_telem_work, K_MSEC(20));
	} else if (strncmp(cmd, "NOTIF:", 6) == 0) {
		printk("[BLE][HASIO] Notification: %s\n", cmd + 6);
		pairing_pin_popup_active = false;
		notif_popup_show_wire(cmd + 6);
		(void)zbus_chan_notify(&chan_time, K_NO_WAIT);
		(void)k_work_reschedule(&hasio_telem_work, K_MSEC(20));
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
	} else if (strcmp(cmd, "SNAP") == 0) {
		(void)k_work_reschedule(&hasio_telem_work, K_MSEC(10));
	} else if (strcmp(cmd, "UNPAIR") == 0) {
		printk("[BLE][SMP] Unpair requested by companion app; clearing bonds\n");
		(void)bt_unpair(BT_ID_DEFAULT, NULL);
	} else if (strncmp(cmd, "SYNC", 4) == 0 && (cmd[4] == '\0' || cmd[4] == ':')) {
		uint32_t min_seq = 0U;

		if (cmd[4] == ':') {
			min_seq = (uint32_t)strtoul(cmd + 5, NULL, 10);
		}
		(void)k_mutex_lock(&ble_mutex, K_FOREVER);
		log_sync_min_seq = min_seq;
		log_sync_sent_count = 0U;
		log_sync_needs_init = true;
		log_sync_active = true;
		(void)k_mutex_unlock(&ble_mutex);
		(void)k_work_reschedule(&hasio_log_sync_work, K_MSEC(5));
	}

	return len;
}

/*
 * CTS GATT Client: on connect, discovers & reads peer's 0x2A0F (Local Time Info) FIRST
 * so TZ/DST offset is known, then discovers & reads 0x2A2B (Current Time -> UTC).
 */
static struct bt_uuid_16 lti_disc_uuid = BT_UUID_INIT_16(BT_UUID_GATT_LTI_VAL);
static struct bt_uuid_16 cts_disc_uuid = BT_UUID_INIT_16(BT_UUID_CTS_CURRENT_TIME_VAL);
static struct bt_gatt_discover_params cts_disc_params;
static struct bt_gatt_read_params cts_read_params;
static bool cts_client_busy;

static uint8_t cts_client_read_cb(struct bt_conn *conn, uint8_t err,
				  struct bt_gatt_read_params *params,
				  const void *data, uint16_t length)
{
	ARG_UNUSED(conn);
	ARG_UNUSED(params);

	cts_client_busy = false;
	if (err == 0U && data != NULL && length >= 7U) {
		(void)apply_cts_payload((const uint8_t *)data, length);
	}
	return BT_GATT_ITER_STOP;
}

static uint8_t cts_client_discover_cb(struct bt_conn *conn, const struct bt_gatt_attr *attr,
				      struct bt_gatt_discover_params *params)
{
	ARG_UNUSED(params);

	if (attr == NULL) {
		cts_client_busy = false;
		return BT_GATT_ITER_STOP;
	}

	uint16_t val_handle = bt_gatt_attr_value_handle(attr);

	memset(&cts_read_params, 0, sizeof(cts_read_params));
	cts_read_params.func = cts_client_read_cb;
	cts_read_params.handle_count = 1U;
	cts_read_params.single.handle = val_handle;
	cts_read_params.single.offset = 0U;
	if (bt_gatt_read(conn, &cts_read_params) != 0) {
		cts_client_busy = false;
	}
	return BT_GATT_ITER_STOP;
}

static void start_discover_current_time(struct bt_conn *conn)
{
	memset(&cts_disc_params, 0, sizeof(cts_disc_params));
	cts_disc_params.uuid = &cts_disc_uuid.uuid;
	cts_disc_params.func = cts_client_discover_cb;
	cts_disc_params.start_handle = BT_ATT_FIRST_ATTRIBUTE_HANDLE;
	cts_disc_params.end_handle = BT_ATT_LAST_ATTRIBUTE_HANDLE;
	cts_disc_params.type = BT_GATT_DISCOVER_CHARACTERISTIC;
	if (bt_gatt_discover(conn, &cts_disc_params) != 0) {
		cts_client_busy = false;
	}
}

static uint8_t lti_client_read_cb(struct bt_conn *conn, uint8_t err,
				  struct bt_gatt_read_params *params,
				  const void *data, uint16_t length)
{
	ARG_UNUSED(params);

	if (err == 0U && data != NULL && length >= 2U) {
		(void)apply_lti_payload((const uint8_t *)data, length);
	}
	start_discover_current_time(conn);
	return BT_GATT_ITER_STOP;
}

static uint8_t lti_client_discover_cb(struct bt_conn *conn, const struct bt_gatt_attr *attr,
				      struct bt_gatt_discover_params *params)
{
	ARG_UNUSED(params);

	if (attr == NULL) {
		/* Peer doesn't expose 0x2A0F: proceed straight to 0x2A2B using saved TZ */
		start_discover_current_time(conn);
		return BT_GATT_ITER_STOP;
	}

	uint16_t val_handle = bt_gatt_attr_value_handle(attr);

	memset(&cts_read_params, 0, sizeof(cts_read_params));
	cts_read_params.func = lti_client_read_cb;
	cts_read_params.handle_count = 1U;
	cts_read_params.single.handle = val_handle;
	cts_read_params.single.offset = 0U;
	if (bt_gatt_read(conn, &cts_read_params) != 0) {
		start_discover_current_time(conn);
	}
	return BT_GATT_ITER_STOP;
}

static void cts_client_work_fn(struct k_work *work)
{
	ARG_UNUSED(work);

	(void)k_mutex_lock(&ble_mutex, K_FOREVER);
	struct bt_conn *conn = (active_conn != NULL && !cts_client_busy)
		? bt_conn_ref(active_conn)
		: NULL;
	if (conn != NULL) {
		cts_client_busy = true;
	}
	(void)k_mutex_unlock(&ble_mutex);

	if (conn == NULL) {
		return;
	}

	memset(&cts_disc_params, 0, sizeof(cts_disc_params));
	cts_disc_params.uuid = &lti_disc_uuid.uuid;
	cts_disc_params.func = lti_client_discover_cb;
	cts_disc_params.start_handle = BT_ATT_FIRST_ATTRIBUTE_HANDLE;
	cts_disc_params.end_handle = BT_ATT_LAST_ATTRIBUTE_HANDLE;
	cts_disc_params.type = BT_GATT_DISCOVER_CHARACTERISTIC;
	if (bt_gatt_discover(conn, &cts_disc_params) != 0) {
		start_discover_current_time(conn);
	}
	bt_conn_unref(conn);
}

/* =========================================================================
 * BLE State Machine & Connection Management
 * ========================================================================= */
static void publish_ble_if_changed_locked(bool force)
{
	static enum watch_ble_mode last_pub_mode = WATCH_BLE_MODE_COUNT;
	static enum watch_ble_state last_pub_state = (enum watch_ble_state)99;
	static bool last_pub_gear;

	if (!force &&
	    target_mode == last_pub_mode &&
	    cur_state == last_pub_state &&
	    want_fast_gear == last_pub_gear) {
		return;
	}

	last_pub_mode = target_mode;
	last_pub_state = cur_state;
	last_pub_gear = want_fast_gear;

	struct watch_ble_msg msg = {
		.mode = target_mode,
		.state = cur_state,
		.fast_gear = want_fast_gear,
	};

	(void)zbus_chan_pub(&chan_ble, &msg, K_MSEC(20));
}

static void update_conn_gear(struct bt_conn *conn, bool fast)
{
	if (conn == NULL) {
		return;
	}

	/* USB_DOCKED: 15..30 ms, latency 0, 4 s timeout; Battery (Android): 45..60 ms, latency 14, 6 s timeout */
	struct bt_le_conn_param param = {
		.interval_min = fast ? 12U : 36U,
		.interval_max = fast ? 24U : 48U,
		.latency      = fast ? 0U  : 14U,
		.timeout      = fast ? 400U : 600U,
	};

	(void)bt_conn_le_param_update(conn, &param);
}

static int start_adv_with_gear(bool fast)
{
	/* USB_DOCKED: 100..150 ms fast discovery; Battery: 800..1200 ms ultra-low-power */
	struct bt_le_adv_param adv_param = BT_LE_ADV_PARAM_INIT(
		BT_LE_ADV_OPT_CONN,
		fast ? 0x00A0U : 0x0500U,
		fast ? 0x00F0U : 0x0780U,
		NULL);

	int err = bt_le_adv_start(&adv_param, ad_packets, ARRAY_SIZE(ad_packets), NULL, 0U);

	if (err == 0 || err == -EALREADY) {
		adv_running = true;
		active_adv_fast = fast;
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
	bool boost_active = (!want_fast_gear && now_ms < adv_boost_until_ms);

	return want_fast_gear || boost_active;
}

static void schedule_adv_boost_timer_if_needed_locked(void)
{
	int64_t now_ms = k_uptime_get();
	bool boost_active = (!want_fast_gear && now_ms < adv_boost_until_ms);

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
	if (adv_running && !active_adv_fast) {
		(void)bt_le_adv_stop();
		adv_running = false;
	}
	int err = adv_running ? 0 : start_adv_with_gear(true);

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
	if (adv_running && active_adv_fast) {
		(void)bt_le_adv_stop();
		adv_running = false;
	}
	int err = adv_running ? 0 : start_adv_with_gear(false);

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
		update_conn_gear(active_conn, want_fast_gear);
	}
	publish_ble_if_changed_locked(false);

	/* Take initial RSSI sample on connect */
	(void)k_work_reschedule(&ble_rssi_work, K_MSEC(100));

	/* Fallback GATT Client CTS discovery if peer doesn't push 0x2A2B within 2.5s */
	(void)k_work_reschedule(&cts_client_work, K_MSEC(2500));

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
		update_conn_gear(active_conn, want_fast_gear);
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
	(void)k_work_cancel_delayable(&cts_client_work);
	(void)k_work_cancel_delayable(&hasio_telem_work);
	(void)k_work_cancel_delayable(&hasio_log_sync_work);
	(void)k_work_cancel_delayable(&ble_disc_watchdog_work);
	dismiss_pairing_pin_popup_if_active();
	media_app_clear();

	if (active_conn != NULL) {
		bt_conn_unref(active_conn);
		active_conn = NULL;
	}
	hasio_telem_notify_en = false;
	hasio_log_notify_en = false;
	log_sync_active = false;
	log_sync_needs_init = false;
	cts_client_busy = false;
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
	if (hasio_telem_notify_en) {
		(void)k_work_reschedule(&hasio_telem_work, K_MSEC(50));
	}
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
	(void)k_work_cancel_delayable(&hasio_telem_work);
	(void)k_work_cancel_delayable(&hasio_log_sync_work);
}

/* --- 5d. BLE_ST_CONN_DISCONNECTING (Child of BLE_ST_CONNECTED) --- */
static void st_conn_disconnecting_entry(void *obj)
{
	ARG_UNUSED(obj);
	(void)k_work_cancel_delayable(&cts_client_work);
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
 * ========================================================================= */
static void on_bt_le_param_updated(struct bt_conn *conn, uint16_t interval,
				   uint16_t latency, uint16_t timeout)
{
	ARG_UNUSED(conn);

	(void)k_mutex_lock(&ble_mutex, K_FOREVER);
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
	ARG_UNUSED(conn);
	printk("[BLE][SMP] Passkey display -> %06u\n", passkey);
	(void)k_mutex_lock(&ble_mutex, K_FOREVER);
	ble_sm.pending_passkey = (uint32_t)passkey;
	(void)k_mutex_unlock(&ble_mutex);
	ble_sm_post_event(BLE_EVT_AUTH_PIN_DISPLAY, (uint32_t)passkey);
}

static void on_auth_cancel(struct bt_conn *conn)
{
	ARG_UNUSED(conn);
	printk("[BLE][SMP] Pairing cancelled\n");
	ble_sm_post_event(BLE_EVT_AUTH_CANCEL, 0U);
}

static void on_pairing_complete(struct bt_conn *conn, bool bonded)
{
	ARG_UNUSED(conn);
	printk("[BLE][SMP] Pairing complete (bonded=%u)\n", bonded ? 1U : 0U);
	ble_sm_post_event(BLE_EVT_SECURITY_OK, bonded ? 1U : 0U);
}

static void on_pairing_failed(struct bt_conn *conn, enum bt_security_err reason)
{
	ARG_UNUSED(conn);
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
	ARG_UNUSED(conn);
	ble_sm_post_event(BLE_EVT_BT_DISCONNECTED, reason);
}

static void on_bt_security_changed(struct bt_conn *conn, bt_security_t level,
				   enum bt_security_err err)
{
	ARG_UNUSED(conn);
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
	out->fast_gear = want_fast_gear;
	(void)k_mutex_unlock(&ble_mutex);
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
	out->fast_gear = want_fast_gear;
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
	bool fast = (pwr_state == WATCH_POWER_USB_DOCKED);

	(void)k_mutex_lock(&ble_mutex, K_FOREVER);
	bool changed = (want_fast_gear != fast);

	want_fast_gear = fast;
	(void)k_mutex_unlock(&ble_mutex);

	if (changed) {
		ble_sm_post_event(BLE_EVT_GEAR_CHANGED, fast ? 1U : 0U);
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
