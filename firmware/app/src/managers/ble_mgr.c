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
#include "managers/time_mgr.h"

#include <string.h>
#include <zephyr/kernel.h>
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
	BT_DATA_BYTES(BT_DATA_UUID16_ALL,
		      BT_UUID_16_ENCODE(BT_UUID_BAS_VAL),
		      BT_UUID_16_ENCODE(BT_UUID_CTS_VAL)),
	BT_DATA(BT_DATA_NAME_COMPLETE, CONFIG_BT_DEVICE_NAME,
		sizeof(CONFIG_BT_DEVICE_NAME) - 1U),
};

static K_MUTEX_DEFINE(ble_mutex);
static struct bt_conn *active_conn;
static bool controller_enabled;
static bool adv_running;
static bool active_adv_fast;
static bool want_fast_gear;

static enum watch_ble_mode target_mode = WATCH_BLE_MODE_ADV;
static enum watch_ble_state cur_state = WATCH_BLE_STATE_OFF;

static void ble_apply_work_fn(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(ble_apply_work, ble_apply_work_fn);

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

	int err = time_mgr_set_datetime_src(year, month, mday, hour, min, sec, WATCH_TIME_SRC_BLE);

	if (err == 0) {
		int16_t tz_m = time_mgr_get_tz_offset_min();

		printk("[BLE][CTS] Synced local -> %04u-%02u-%02u %02u:%02u:%02u (tz=%+d min, utc=%u)\n",
		       year, month, mday, hour, min, sec, (int)tz_m,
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
	cts[8] = 0U; /* fractions256 */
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
	return len;
}

BT_GATT_SERVICE_DEFINE(watch_cts_svc,
	BT_GATT_PRIMARY_SERVICE(BT_UUID_CTS),
	BT_GATT_CHARACTERISTIC(BT_UUID_CTS_CURRENT_TIME,
			       BT_GATT_CHRC_READ | BT_GATT_CHRC_WRITE,
			       BT_GATT_PERM_READ | BT_GATT_PERM_WRITE,
			       cts_read_cb, cts_write_cb, NULL),
	BT_GATT_CHARACTERISTIC(BT_UUID_DECLARE_16(BT_UUID_GATT_LTI_VAL),
			       BT_GATT_CHRC_READ | BT_GATT_CHRC_WRITE,
			       BT_GATT_PERM_READ | BT_GATT_PERM_WRITE,
			       lti_read_cb, lti_write_cb, NULL),
);

/*
 * CTS GATT Client: on connect, discovers & reads peer's 0x2A0F (Local Time Info) FIRST
 * so TZ/DST offset is known, then discovers & reads 0x2A2B (Current Time -> UTC).
 */
static struct bt_uuid_16 lti_disc_uuid = BT_UUID_INIT_16(BT_UUID_GATT_LTI_VAL);
static struct bt_uuid_16 cts_disc_uuid = BT_UUID_INIT_16(BT_UUID_CTS_CURRENT_TIME_VAL);
static struct bt_gatt_discover_params cts_disc_params;
static struct bt_gatt_read_params cts_read_params;

static uint8_t cts_client_read_cb(struct bt_conn *conn, uint8_t err,
				  struct bt_gatt_read_params *params,
				  const void *data, uint16_t length)
{
	ARG_UNUSED(conn);
	ARG_UNUSED(params);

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
		return BT_GATT_ITER_STOP;
	}

	uint16_t val_handle = bt_gatt_attr_value_handle(attr);

	memset(&cts_read_params, 0, sizeof(cts_read_params));
	cts_read_params.func = cts_client_read_cb;
	cts_read_params.handle_count = 1U;
	cts_read_params.single.handle = val_handle;
	cts_read_params.single.offset = 0U;
	(void)bt_gatt_read(conn, &cts_read_params);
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
	(void)bt_gatt_discover(conn, &cts_disc_params);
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
	struct bt_conn *conn = (active_conn != NULL) ? bt_conn_ref(active_conn) : NULL;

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

static K_WORK_DELAYABLE_DEFINE(cts_client_work, cts_client_work_fn);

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

	/* USB_DOCKED: 15..30 ms, 0 latency; Battery: 45..75 ms, latency 4 */
	struct bt_le_conn_param param = {
		.interval_min = fast ? 12U : 36U,
		.interval_max = fast ? 24U : 60U,
		.latency      = fast ? 0U  : 4U,
		.timeout      = 400U,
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

static void on_bt_connected(struct bt_conn *conn, uint8_t err)
{
	if (err != 0U) {
		(void)k_work_reschedule(&ble_apply_work, K_MSEC(50));
		return;
	}

	(void)k_mutex_lock(&ble_mutex, K_FOREVER);
	if (active_conn != NULL) {
		bt_conn_unref(active_conn);
	}
	active_conn = bt_conn_ref(conn);
	adv_running = false;
	cur_state = WATCH_BLE_STATE_CONNECTED;
	bool fast = want_fast_gear;

	publish_ble_if_changed_locked(false);
	(void)k_mutex_unlock(&ble_mutex);

	update_conn_gear(conn, fast);

	/* Query peer for Current Time Service (0x1805 / 0x2A2B) after link settles */
	(void)k_work_reschedule(&cts_client_work, K_MSEC(400));

	/* If user switched mode to ON or OFF right as connection completed, apply cleanly */
	if (target_mode != WATCH_BLE_MODE_ADV) {
		(void)k_work_reschedule(&ble_apply_work, K_MSEC(20));
	}
}

static void on_bt_disconnected(struct bt_conn *conn, uint8_t reason)
{
	ARG_UNUSED(conn);
	ARG_UNUSED(reason);

	(void)k_work_cancel_delayable(&cts_client_work);

	(void)k_mutex_lock(&ble_mutex, K_FOREVER);
	if (active_conn != NULL) {
		bt_conn_unref(active_conn);
		active_conn = NULL;
	}
	adv_running = false;
	if (controller_enabled) {
		cur_state = WATCH_BLE_STATE_ON;
	} else {
		cur_state = WATCH_BLE_STATE_OFF;
	}
	publish_ble_if_changed_locked(false);
	(void)k_mutex_unlock(&ble_mutex);

	/* Transition to ADVERTISING (if mode==ADV) or complete bt_disable() (if mode==OFF) */
	(void)k_work_reschedule(&ble_apply_work, K_MSEC(30));
}

BT_CONN_CB_DEFINE(watch_bt_conn_cbs) = {
	.connected = on_bt_connected,
	.disconnected = on_bt_disconnected,
};

static void ble_apply_work_fn(struct k_work *work)
{
	ARG_UNUSED(work);

	(void)k_mutex_lock(&ble_mutex, K_FOREVER);

	if (target_mode == WATCH_BLE_MODE_OFF) {
		if (adv_running) {
			(void)bt_le_adv_stop();
			adv_running = false;
		}
		if (active_conn != NULL) {
			/* Disconnect asynchronously first; on_bt_disconnected will finish OFF */
			(void)bt_conn_disconnect(active_conn, BT_HCI_ERR_REMOTE_USER_TERM_CONN);
			(void)k_mutex_unlock(&ble_mutex);
			return;
		}
		if (controller_enabled) {
			int err = bt_disable();

			if (err == 0 || err == -EALREADY) {
				controller_enabled = false;
			}
		}
		cur_state = WATCH_BLE_STATE_OFF;
		publish_ble_if_changed_locked(false);
		(void)k_mutex_unlock(&ble_mutex);
		return;
	}

	/* Modes WATCH_BLE_MODE_ON and WATCH_BLE_MODE_ADV require the BLE stack enabled */
	if (!controller_enabled) {
		int err = bt_enable(NULL);

		if (err != 0 && err != -EALREADY) {
			printk("[BLE][ERR] bt_enable failed (%d)\n", err);
			cur_state = WATCH_BLE_STATE_OFF;
			publish_ble_if_changed_locked(false);
			(void)k_mutex_unlock(&ble_mutex);
			return;
		}
		controller_enabled = true;
	}

	if (target_mode == WATCH_BLE_MODE_ON) {
		if (adv_running) {
			(void)bt_le_adv_stop();
			adv_running = false;
		}
		if (active_conn != NULL) {
			(void)bt_conn_disconnect(active_conn, BT_HCI_ERR_REMOTE_USER_TERM_CONN);
			(void)k_mutex_unlock(&ble_mutex);
			return;
		}
		cur_state = WATCH_BLE_STATE_ON;
		publish_ble_if_changed_locked(false);
		(void)k_mutex_unlock(&ble_mutex);
		return;
	}

	/* WATCH_BLE_MODE_ADV */
	if (active_conn != NULL) {
		cur_state = WATCH_BLE_STATE_CONNECTED;
		update_conn_gear(active_conn, want_fast_gear);
		publish_ble_if_changed_locked(false);
		(void)k_mutex_unlock(&ble_mutex);
		return;
	}

	if (adv_running && active_adv_fast != want_fast_gear) {
		(void)bt_le_adv_stop();
		adv_running = false;
	}

	if (!adv_running) {
		if (start_adv_with_gear(want_fast_gear) == 0) {
			cur_state = WATCH_BLE_STATE_ADVERTISING;
		} else {
			cur_state = WATCH_BLE_STATE_ON;
		}
	} else {
		cur_state = WATCH_BLE_STATE_ADVERTISING;
	}

	publish_ble_if_changed_locked(false);
	(void)k_mutex_unlock(&ble_mutex);
}

int ble_mgr_init(void)
{
	if (IS_ENABLED(CONFIG_SETTINGS)) {
		uint8_t saved_mode = (uint8_t)WATCH_BLE_MODE_ADV;

		if (settings_load_one(BLE_MODE_SETTINGS_KEY, &saved_mode, sizeof(saved_mode)) ==
		    (ssize_t)sizeof(saved_mode) && saved_mode < (uint8_t)WATCH_BLE_MODE_COUNT) {
			target_mode = (enum watch_ble_mode)saved_mode;
		}
	}

	(void)k_mutex_lock(&ble_mutex, K_FOREVER);
	publish_ble_if_changed_locked(true);
	(void)k_mutex_unlock(&ble_mutex);

	(void)k_work_reschedule(&ble_apply_work, K_NO_WAIT);
	return 0;
}

void ble_mgr_set_mode(enum watch_ble_mode mode)
{
	if ((unsigned int)mode >= (unsigned int)WATCH_BLE_MODE_COUNT) {
		return;
	}

	(void)k_mutex_lock(&ble_mutex, K_FOREVER);
	target_mode = mode;
	publish_ble_if_changed_locked(false);
	(void)k_mutex_unlock(&ble_mutex);

	if (IS_ENABLED(CONFIG_SETTINGS)) {
		uint8_t v = (uint8_t)mode;

		(void)settings_save_one(BLE_MODE_SETTINGS_KEY, &v, sizeof(v));
	}

	(void)k_work_reschedule(&ble_apply_work, K_NO_WAIT);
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

void ble_mgr_set_power_state(enum watch_power_state pwr_state)
{
	bool fast = (pwr_state == WATCH_POWER_USB_DOCKED);

	(void)k_mutex_lock(&ble_mutex, K_FOREVER);
	bool changed = (want_fast_gear != fast);

	want_fast_gear = fast;
	(void)k_mutex_unlock(&ble_mutex);

	if (changed) {
		(void)k_work_reschedule(&ble_apply_work, K_MSEC(10));
	}
}

void ble_mgr_notify_battery_level(uint8_t soc_pct)
{
	if (soc_pct > 100U) {
		soc_pct = 100U;
	}
	if (controller_enabled) {
		(void)bt_bas_set_battery_level(soc_pct);
	}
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
