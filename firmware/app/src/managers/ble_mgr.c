/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * Bluetooth LE 5.4 Status & Two-Gear Power Manager (`OFF` / `ON` / `ADV` / `CONNECTED`)
 *
 * States published on `chan_ble`:
 *   - WATCH_BLE_STATE_OFF         : Radio disabled (`bt_disable()` / `sdc_disable()`, 0 uA)
 *   - WATCH_BLE_STATE_ON          : Host & Controller enabled, non-advertising standby
 *   - WATCH_BLE_STATE_ADVERTISING : Connectable BLE 5.4 advertising ("SW-rev13" + BAS)
 *   - WATCH_BLE_STATE_CONNECTED   : Central connected (2-gear conn params: USB vs Battery)
 */

#include "managers/ble_mgr.h"
#include "managers/flash_log.h"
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

/*
 * SmartWatch Binary Sync & Time GATT Service
 *   Service   : 53570001-1313-4000-8000-00805F9B34FB
 *   SYNC_INFO : 53570002-1313-4000-8000-00805F9B34FB (Read, 20 B)
 *   SYNC_CTRL : 53570003-1313-4000-8000-00805F9B34FB (Write)
 *   SYNC_DATA : 53570004-1313-4000-8000-00805F9B34FB (Notify, N * 32 B + 4 B EOF)
 */
#define BT_UUID_WATCH_SYNC_SVC_VAL \
	BT_UUID_128_ENCODE(0x53570001, 0x1313, 0x4000, 0x8000, 0x00805F9B34FB)
#define BT_UUID_WATCH_SYNC_INFO_VAL \
	BT_UUID_128_ENCODE(0x53570002, 0x1313, 0x4000, 0x8000, 0x00805F9B34FB)
#define BT_UUID_WATCH_SYNC_CTRL_VAL \
	BT_UUID_128_ENCODE(0x53570003, 0x1313, 0x4000, 0x8000, 0x00805F9B34FB)
#define BT_UUID_WATCH_SYNC_DATA_VAL \
	BT_UUID_128_ENCODE(0x53570004, 0x1313, 0x4000, 0x8000, 0x00805F9B34FB)

static struct bt_uuid_128 watch_sync_svc_uuid  = BT_UUID_INIT_128(BT_UUID_WATCH_SYNC_SVC_VAL);
static struct bt_uuid_128 watch_sync_info_uuid = BT_UUID_INIT_128(BT_UUID_WATCH_SYNC_INFO_VAL);
static struct bt_uuid_128 watch_sync_ctrl_uuid = BT_UUID_INIT_128(BT_UUID_WATCH_SYNC_CTRL_VAL);
static struct bt_uuid_128 watch_sync_data_uuid = BT_UUID_INIT_128(BT_UUID_WATCH_SYNC_DATA_VAL);

#define SYNC_CMD_SET_TIME     0x01U /* [0x01, le32 unix_ts] */
#define SYNC_CMD_START_STREAM 0x02U /* [0x02, le32 start_seq, le16 max_count (0=all)] */
#define SYNC_CMD_ABORT_STREAM 0x03U /* [0x03] */

static bool sync_notify_enabled;
static bool sync_stream_active;
static uint32_t sync_cur_seq;
static uint32_t sync_end_seq;

static void ble_sync_work_fn(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(ble_sync_work, ble_sync_work_fn);

static const struct bt_data ad_packets[] = {
	BT_DATA_BYTES(BT_DATA_FLAGS, (BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR)),
	BT_DATA_BYTES(BT_DATA_UUID16_ALL, BT_UUID_16_ENCODE(BT_UUID_BAS_VAL)),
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

static void sync_ccc_changed(const struct bt_gatt_attr *attr, uint16_t value)
{
	ARG_UNUSED(attr);
	sync_notify_enabled = (value == BT_GATT_CCC_NOTIFY);
	if (!sync_notify_enabled) {
		sync_stream_active = false;
	}
}

static ssize_t read_sync_info(struct bt_conn *conn, const struct bt_gatt_attr *attr,
			      void *buf, uint16_t len, uint16_t offset)
{
	struct flash_log_info fl;

	flash_log_get_info(&fl);

	uint8_t pkt[20];
	uint32_t uptime_s = (uint32_t)(k_uptime_get() / 1000LL);
	uint32_t unix_ts = time_mgr_get_unix_sec();

	sys_put_le32(fl.tail_seq, &pkt[0]);
	sys_put_le32(fl.head_seq, &pkt[4]);
	sys_put_le32(uptime_s,    &pkt[8]);
	sys_put_le32(unix_ts,     &pkt[12]);
	sys_put_le16(fl.boot_id,  &pkt[16]);
	pkt[18] = (uint8_t)time_mgr_get_source();
	pkt[19] = fl.ready ? 0x01U : 0x00U;

	return bt_gatt_attr_read(conn, attr, buf, len, offset, pkt, sizeof(pkt));
}

static ssize_t write_sync_ctrl(struct bt_conn *conn, const struct bt_gatt_attr *attr,
			       const void *buf, uint16_t len, uint16_t offset, uint8_t flags)
{
	ARG_UNUSED(conn);
	ARG_UNUSED(attr);
	ARG_UNUSED(flags);

	if (offset != 0U || len < 1U) {
		return BT_GATT_ERR(BT_ATT_ERR_INVALID_ATTRIBUTE_LEN);
	}

	const uint8_t *cmd = (const uint8_t *)buf;

	if (cmd[0] == SYNC_CMD_SET_TIME) {
		if (len < 5U) {
			return BT_GATT_ERR(BT_ATT_ERR_INVALID_ATTRIBUTE_LEN);
		}
		uint32_t unix_ts = sys_get_le32(&cmd[1]);

		if (time_mgr_set_unix_sec(unix_ts, WATCH_TIME_SRC_BLE) != 0) {
			return BT_GATT_ERR(BT_ATT_ERR_VALUE_NOT_ALLOWED);
		}
		printk("[BLE] Time synced via BLE: unix_ts=%u\n", unix_ts);
		return len;
	}

	if (cmd[0] == SYNC_CMD_START_STREAM) {
		if (len < 7U) {
			return BT_GATT_ERR(BT_ATT_ERR_INVALID_ATTRIBUTE_LEN);
		}
		uint32_t start_seq = sys_get_le32(&cmd[1]);
		uint16_t max_count = sys_get_le16(&cmd[5]);

		/* Flush SRAM buffer first so all recent minutes are included */
		(void)flash_log_flush();

		struct flash_log_info fl;

		flash_log_get_info(&fl);
		if (start_seq < fl.tail_seq) {
			start_seq = fl.tail_seq;
		}
		uint32_t end_seq = fl.head_seq;

		if (max_count > 0U && (start_seq + max_count) < end_seq) {
			end_seq = start_seq + max_count;
		}

		(void)k_mutex_lock(&ble_mutex, K_FOREVER);
		sync_cur_seq = start_seq;
		sync_end_seq = end_seq;
		sync_stream_active = true;
		(void)k_mutex_unlock(&ble_mutex);

		(void)k_work_reschedule(&ble_sync_work, K_MSEC(5));
		return len;
	}

	if (cmd[0] == SYNC_CMD_ABORT_STREAM) {
		(void)k_mutex_lock(&ble_mutex, K_FOREVER);
		sync_stream_active = false;
		(void)k_mutex_unlock(&ble_mutex);
		return len;
	}

	return BT_GATT_ERR(BT_ATT_ERR_NOT_SUPPORTED);
}

BT_GATT_SERVICE_DEFINE(watch_sync_svc,
	BT_GATT_PRIMARY_SERVICE(&watch_sync_svc_uuid),
	BT_GATT_CHARACTERISTIC(&watch_sync_info_uuid.uuid,
			       BT_GATT_CHRC_READ,
			       BT_GATT_PERM_READ,
			       read_sync_info, NULL, NULL),
	BT_GATT_CHARACTERISTIC(&watch_sync_ctrl_uuid.uuid,
			       BT_GATT_CHRC_WRITE | BT_GATT_CHRC_WRITE_WITHOUT_RESP,
			       BT_GATT_PERM_WRITE,
			       NULL, write_sync_ctrl, NULL),
	BT_GATT_CHARACTERISTIC(&watch_sync_data_uuid.uuid,
			       BT_GATT_CHRC_NOTIFY,
			       BT_GATT_PERM_NONE,
			       NULL, NULL, NULL),
	BT_GATT_CCC(sync_ccc_changed, BT_GATT_PERM_READ | BT_GATT_PERM_WRITE),
);

static void ble_sync_work_fn(struct k_work *work)
{
	ARG_UNUSED(work);

	(void)k_mutex_lock(&ble_mutex, K_FOREVER);
	struct bt_conn *conn = (active_conn != NULL) ? bt_conn_ref(active_conn) : NULL;
	bool active = sync_stream_active && sync_notify_enabled && (conn != NULL);
	uint32_t cur = sync_cur_seq;
	uint32_t end = sync_end_seq;

	(void)k_mutex_unlock(&ble_mutex);

	if (!active) {
		if (conn != NULL) {
			bt_conn_unref(conn);
		}
		return;
	}

	/* SYNC_DATA value attr is at index 6 of watch_sync_svc.attrs */
	const struct bt_gatt_attr *data_attr = &watch_sync_svc.attrs[6];

	if (cur >= end) {
		static const uint8_t eof_marker[4] = { 0xFFU, 0xFFU, 0xFFU, 0xFFU };
		int err = bt_gatt_notify(conn, data_attr, eof_marker, sizeof(eof_marker));

		bt_conn_unref(conn);
		if (err == -ENOMEM || err == -EAGAIN) {
			(void)k_work_reschedule(&ble_sync_work, K_MSEC(10));
			return;
		}
		(void)k_mutex_lock(&ble_mutex, K_FOREVER);
		sync_stream_active = false;
		(void)k_mutex_unlock(&ble_mutex);
		return;
	}

	uint16_t mtu = bt_gatt_get_mtu(conn);
	uint16_t max_payload = (mtu > 3U) ? (uint16_t)(mtu - 3U) : 20U;
	uint32_t per_pkt = max_payload / FLASH_LOG_REC_SIZE;

	if (per_pkt > 6U) {
		per_pkt = 6U;
	}
	if (per_pkt < 1U) {
		per_pkt = 1U;
	}

	struct flash_log_rec batch[6];
	uint32_t n_loaded = 0U;

	while (n_loaded < per_pkt && cur < end) {
		if (flash_log_read_by_seq(cur, &batch[n_loaded]) == 0) {
			n_loaded++;
		}
		cur++;
	}

	if (n_loaded > 0U) {
		int err = bt_gatt_notify(conn, data_attr, batch,
					 (uint16_t)(n_loaded * FLASH_LOG_REC_SIZE));

		if (err == -ENOMEM || err == -EAGAIN) {
			bt_conn_unref(conn);
			(void)k_work_reschedule(&ble_sync_work, K_MSEC(8));
			return;
		}
	}

	bt_conn_unref(conn);

	(void)k_mutex_lock(&ble_mutex, K_FOREVER);
	sync_cur_seq = cur;
	bool still_going = sync_stream_active;

	(void)k_mutex_unlock(&ble_mutex);

	if (still_going) {
		(void)k_work_reschedule(&ble_sync_work, K_MSEC(2));
	}
}

static void on_bt_connected(struct bt_conn *conn, uint8_t err)
{
	if (err != 0U) {
		(void)k_work_reschedule(&ble_apply_work, K_MSEC(50));
		return;
	}

	(void)k_mutex_lock(&ble_mutex, K_FOREVER);
	sync_stream_active = false;
	sync_notify_enabled = false;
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

	/* If user switched mode to ON or OFF right as connection completed, apply cleanly */
	if (target_mode != WATCH_BLE_MODE_ADV) {
		(void)k_work_reschedule(&ble_apply_work, K_MSEC(20));
	}
}

static void on_bt_disconnected(struct bt_conn *conn, uint8_t reason)
{
	ARG_UNUSED(conn);
	ARG_UNUSED(reason);

	(void)k_mutex_lock(&ble_mutex, K_FOREVER);
	sync_stream_active = false;
	sync_notify_enabled = false;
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
