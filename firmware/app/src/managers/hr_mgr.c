/*
 * Copyright (c) 2026 SmartWatch Project
 * SPDX-License-Identifier: Apache-2.0
 *
 * BLE Central Heart Rate Monitor Manager (Polar H9 / HRS 0x180D + BAS 0x180F)
 *
 * Coexists with the phone BLE peripheral link via CONFIG_BT_MAX_CONN=2 and
 * CONFIG_BT_CTLR_SDC_PERIPHERAL_COUNT=1.
 */

#include "managers/hr_mgr.h"
#include "managers/ble_mgr.h"
#include "managers/sports_mgr.h"

#include <stdio.h>
#include <string.h>
#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/hci.h>
#include <zephyr/bluetooth/uuid.h>
#include <zephyr/kernel.h>
#include <zephyr/settings/settings.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/util.h>
#include <zephyr/zbus/zbus.h>

#define HR_SENSOR_SETTINGS_KEY     "sw/hr_sensor"
#define HR_SCAN_TIMEOUT_MS         30000U
#define HR_CONN_TIMEOUT_MS         12000U   /* 12 s active initiate window per attempt */
#define HR_STALE_TIMEOUT_MS        8000U    /* 8 s without HRS notify -> clear live BPM */
#define HR_BAS_POLL_PERIOD_MS      300000U  /* 5 min fallback if BAS notify unsupported */
#define HR_RECONN_INITIAL_DELAY_MS 2000U    /* Fast 2 s first retry after unexpected drop */
#define HR_RECONN_RETRY_DELAY_MS   5000U    /* 5 s delay between subsequent retry attempts */
#define HR_RECONN_IDLE_WINDOW_MS   180000LL /* Retry up to 3 min after dropout when idle */

/*
 * Hardened Central HR Connection Parameters:
 *   - Interval : 30..60 ms (24..48 x 1.25 ms) — responsive discovery & 1 Hz HRS
 *   - Latency  : 0 (peripheral wakes every interval; does NOT govern dropout timeout)
 *   - Timeout  : 10.0 s (1000 x 10 ms) — tolerates ~166..333 missed RF events before drop
 */
#define HR_CONN_INT_MIN_1P25MS     24U
#define HR_CONN_INT_MAX_1P25MS     48U
#define HR_CONN_LATENCY            0U
#define HR_CONN_TIMEOUT_10MS       1000U
#define HR_CONN_MIN_TIMEOUT_10MS   800U     /* Reject peer param updates with < 8 s timeout */

struct persisted_hr_sensor {
	bt_addr_le_t addr;
	char name[HR_DEVICE_NAME_CAP];
	uint8_t valid;
};

enum hr_disc_stage {
	HR_DISC_NONE = 0,
	HR_DISC_HRS_SVC,
	HR_DISC_HRS_CHRC,
	HR_DISC_HRS_CCC,
	HR_DISC_BAS_SVC,
	HR_DISC_BAS_CHRC,
	HR_DISC_BAS_CCC,
	HR_DISC_DONE,
};

static K_MUTEX_DEFINE(hr_mutex);

static struct bt_conn *hr_conn;
static enum watch_hr_state hr_state = WATCH_HR_STATE_DISCONNECTED;
static bool hr_scan_active;
static bool hr_user_disconnecting;
static bool hr_reconn_active;
static int64_t hr_reconn_deadline_ms;
static uint32_t hr_reconn_attempts;

static uint16_t cur_bpm;
static uint8_t cur_batt_pct = WATCH_HR_BATT_UNKNOWN;
static bool cur_contact_supported;
static bool cur_contact_detected;
static int8_t cur_rssi_dbm = -127;
static int64_t last_hr_rx_ms;
static int64_t last_scan_pub_ms;

/* Continuous beat-phase tracker for smooth BPM status bar flashing */
static int64_t beat_epoch_ms;
static uint16_t beat_period_ms;

static bt_addr_le_t target_addr;
static char target_name[HR_DEVICE_NAME_CAP];
static bool has_target;

static struct persisted_hr_sensor saved_sensor;
static struct hr_scan_device scan_list[HR_SCAN_MAX_DEVICES];
static size_t scan_count;

/* GATT discovery / subscription / read state (single outstanding ATT op at a time) */
static enum hr_disc_stage disc_stage;
static uint16_t hrs_end_handle;
static uint16_t bas_end_handle;
static uint16_t bas_val_handle;
static bool bas_can_notify;
static struct bt_uuid_16 disc_uuid = BT_UUID_INIT_16(0);
static struct bt_gatt_discover_params disc_params;
static struct bt_gatt_subscribe_params hrs_sub_params;
static struct bt_gatt_subscribe_params bas_sub_params;
static struct bt_gatt_read_params bas_read_params;

static void hr_scan_timeout_work_fn(struct k_work *work);
static void hr_conn_timeout_work_fn(struct k_work *work);
static void hr_stale_work_fn(struct k_work *work);
static void hr_bas_poll_work_fn(struct k_work *work);
static void hr_reconn_work_fn(struct k_work *work);
static void hr_gatt_step_work_fn(struct k_work *work);

static K_WORK_DELAYABLE_DEFINE(hr_scan_timeout_work, hr_scan_timeout_work_fn);
static K_WORK_DELAYABLE_DEFINE(hr_conn_timeout_work, hr_conn_timeout_work_fn);
static K_WORK_DELAYABLE_DEFINE(hr_stale_work, hr_stale_work_fn);
static K_WORK_DELAYABLE_DEFINE(hr_bas_poll_work, hr_bas_poll_work_fn);
static K_WORK_DELAYABLE_DEFINE(hr_reconn_work, hr_reconn_work_fn);
static K_WORK_DEFINE(hr_gatt_step_work, hr_gatt_step_work_fn);

static void format_bt_addr(const bt_addr_le_t *addr, char *out, size_t cap)
{
	if (addr == NULL || out == NULL || cap == 0U) {
		return;
	}
	const uint8_t *a = addr->a.val;

	snprintf(out, cap, "%02X:%02X:%02X:%02X:%02X:%02X",
		 a[5], a[4], a[3], a[2], a[1], a[0]);
}

static bool addr_matches_scan_entry(const bt_addr_le_t *addr, const struct hr_scan_device *dev)
{
	return (addr->type == dev->addr_type) &&
	       (memcmp(addr->a.val, dev->addr_val, 6) == 0);
}

static void fill_scan_entry_addr(struct hr_scan_device *dev, const bt_addr_le_t *addr)
{
	dev->addr_type = addr->type;
	memcpy(dev->addr_val, addr->a.val, 6);
	format_bt_addr(addr, dev->addr_str, sizeof(dev->addr_str));
}

static void publish_hr_locked(void)
{
	struct watch_hr_msg msg = {
		.state = hr_state,
		.bpm = cur_bpm,
		.batt_pct = cur_batt_pct,
		.contact_supported = cur_contact_supported,
		.contact_detected = cur_contact_detected,
		.rssi_dbm = cur_rssi_dbm,
		.scan_count = (uint8_t)MIN(scan_count, (size_t)UINT8_MAX),
	};

	(void)zbus_chan_pub(&chan_hr, &msg, K_MSEC(15));
}

static void update_beat_phase_locked(uint16_t bpm, int64_t now_ms)
{
	if (bpm < 30U || bpm > 240U) {
		beat_period_ms = 0U;
		return;
	}
	uint16_t new_period = (uint16_t)(60000U / bpm);

	if (beat_period_ms == 0U) {
		beat_epoch_ms = now_ms;
		beat_period_ms = new_period;
		return;
	}
	if (new_period != beat_period_ms) {
		/* Preserve continuous phase position when BPM changes slightly */
		int64_t elapsed = now_ms - beat_epoch_ms;

		if (elapsed < 0LL) {
			elapsed = 0LL;
		}
		uint32_t old_phase = (uint32_t)(elapsed % (int64_t)beat_period_ms);
		uint32_t new_phase = (uint32_t)(((uint64_t)old_phase * new_period) /
						beat_period_ms);

		beat_epoch_ms = now_ms - (int64_t)new_phase;
		beat_period_ms = new_period;
	}
}

static void save_hr_sensor_if_needed(const bt_addr_le_t *addr, const char *name)
{
	if (addr == NULL) {
		return;
	}
	struct persisted_hr_sensor rec;

	memset(&rec, 0, sizeof(rec));
	rec.addr = *addr;
	if (name != NULL && name[0] != '\0') {
		snprintf(rec.name, sizeof(rec.name), "%s", name);
	} else {
		format_bt_addr(addr, rec.name, sizeof(rec.name));
	}
	rec.valid = 1U;

	bool changed = false;

	(void)k_mutex_lock(&hr_mutex, K_FOREVER);
	if (!saved_sensor.valid ||
	    bt_addr_le_cmp(&saved_sensor.addr, &rec.addr) != 0 ||
	    strcmp(saved_sensor.name, rec.name) != 0) {
		saved_sensor = rec;
		changed = true;
	}
	(void)k_mutex_unlock(&hr_mutex);

	if (changed && IS_ENABLED(CONFIG_SETTINGS)) {
		(void)settings_save_one(HR_SENSOR_SETTINGS_KEY, &rec, sizeof(rec));
	}
}

/* =========================================================================
 * GATT Client Callbacks (HRS 0x180D + BAS 0x180F)
 * ========================================================================= */
static uint8_t hr_notify_cb(struct bt_conn *conn,
			    struct bt_gatt_subscribe_params *params,
			    const void *data, uint16_t length)
{
	ARG_UNUSED(conn);

	if (data == NULL) {
		params->value_handle = 0U;
		return BT_GATT_ITER_STOP;
	}
	if (length < 2U) {
		return BT_GATT_ITER_CONTINUE;
	}

	const uint8_t *p = (const uint8_t *)data;
	uint8_t flags = p[0];
	bool hr_u16 = (flags & BIT(0)) != 0U;
	bool contact_sup = (flags & BIT(2)) != 0U;
	bool contact_det = (flags & BIT(1)) != 0U;
	uint16_t bpm = 0U;

	if (hr_u16) {
		if (length < 3U) {
			return BT_GATT_ITER_CONTINUE;
		}
		bpm = sys_get_le16(&p[1]);
	} else {
		bpm = (uint16_t)p[1];
	}

	bool valid_reading = (bpm > 0U) && (!contact_sup || contact_det);
	int64_t now_ms = k_uptime_get();

	(void)k_mutex_lock(&hr_mutex, K_FOREVER);
	cur_contact_supported = contact_sup;
	cur_contact_detected = contact_det;
	cur_bpm = valid_reading ? bpm : 0U;
	last_hr_rx_ms = now_ms;
	update_beat_phase_locked(cur_bpm, now_ms);
	publish_hr_locked();
	(void)k_mutex_unlock(&hr_mutex);

	(void)k_work_reschedule(&hr_stale_work, K_MSEC(HR_STALE_TIMEOUT_MS));
	sports_mgr_on_hr_sample(bpm, valid_reading);

	return BT_GATT_ITER_CONTINUE;
}

static uint8_t bas_notify_cb(struct bt_conn *conn,
			     struct bt_gatt_subscribe_params *params,
			     const void *data, uint16_t length)
{
	ARG_UNUSED(conn);

	if (data == NULL) {
		params->value_handle = 0U;
		return BT_GATT_ITER_STOP;
	}
	if (length >= 1U) {
		uint8_t pct = ((const uint8_t *)data)[0];

		if (pct <= 100U) {
			(void)k_mutex_lock(&hr_mutex, K_FOREVER);
			cur_batt_pct = pct;
			publish_hr_locked();
			(void)k_mutex_unlock(&hr_mutex);
			printk("[HR] Sensor battery notify: %u%%\n", (unsigned int)pct);
		}
	}
	return BT_GATT_ITER_CONTINUE;
}

static uint8_t bas_read_cb(struct bt_conn *conn, uint8_t err,
			   struct bt_gatt_read_params *params,
			   const void *data, uint16_t length)
{
	ARG_UNUSED(conn);
	ARG_UNUSED(params);

	if (err == 0U && data != NULL && length >= 1U) {
		uint8_t pct = ((const uint8_t *)data)[0];

		if (pct <= 100U) {
			(void)k_mutex_lock(&hr_mutex, K_FOREVER);
			cur_batt_pct = pct;
			publish_hr_locked();
			(void)k_mutex_unlock(&hr_mutex);
			printk("[HR] Sensor battery read: %u%%\n", (unsigned int)pct);
		}
	}

	/* Chain into BAS CCC subscription once after initial battery read if notify supported */
	bool start_bas_ccc = false;

	(void)k_mutex_lock(&hr_mutex, K_FOREVER);
	if (disc_stage == HR_DISC_BAS_CHRC) {
		if (bas_can_notify && bas_val_handle > 0U && bas_val_handle < bas_end_handle) {
			disc_stage = HR_DISC_BAS_CCC;
			start_bas_ccc = true;
		} else {
			disc_stage = HR_DISC_DONE;
		}
	}
	(void)k_mutex_unlock(&hr_mutex);

	if (start_bas_ccc) {
		(void)k_work_submit(&hr_gatt_step_work);
	} else {
		(void)k_work_reschedule(&hr_bas_poll_work, K_MSEC(HR_BAS_POLL_PERIOD_MS));
	}

	return BT_GATT_ITER_STOP;
}

static void hrs_subscribe_cb(struct bt_conn *conn, uint8_t err,
			     struct bt_gatt_subscribe_params *params)
{
	ARG_UNUSED(conn);
	ARG_UNUSED(params);

	if (err != 0U) {
		printk("[HR][ERR] HRS CCC write failed (att err 0x%02x)\n", err);
	} else {
		printk("[HR] Subscribed to Heart Rate Measurement (0x2A37)\n");
		(void)k_mutex_lock(&hr_mutex, K_FOREVER);
		bt_addr_le_t addr_copy = target_addr;
		char name_copy[HR_DEVICE_NAME_CAP];

		snprintf(name_copy, sizeof(name_copy), "%s", target_name);
		(void)k_mutex_unlock(&hr_mutex);
		save_hr_sensor_if_needed(&addr_copy, name_copy);
	}

	/* Proceed to Battery Service discovery strictly after HRS CCC write finishes */
	(void)k_mutex_lock(&hr_mutex, K_FOREVER);
	if (disc_stage == HR_DISC_HRS_CCC) {
		disc_stage = HR_DISC_BAS_SVC;
	}
	(void)k_mutex_unlock(&hr_mutex);
	(void)k_work_submit(&hr_gatt_step_work);
}

static void bas_subscribe_cb(struct bt_conn *conn, uint8_t err,
			     struct bt_gatt_subscribe_params *params)
{
	ARG_UNUSED(conn);
	ARG_UNUSED(params);

	if (err == 0U) {
		printk("[HR] Subscribed to Battery Level notifications (0x2A19)\n");
	}
	(void)k_mutex_lock(&hr_mutex, K_FOREVER);
	disc_stage = HR_DISC_DONE;
	(void)k_mutex_unlock(&hr_mutex);
}

static uint8_t hr_gatt_discover_cb(struct bt_conn *conn,
				   const struct bt_gatt_attr *attr,
				   struct bt_gatt_discover_params *params)
{
	ARG_UNUSED(params);

	if (attr == NULL) {
		/* Service or characteristic not found in range */
		bool advance_to_bas = false;

		(void)k_mutex_lock(&hr_mutex, K_FOREVER);
		if (disc_stage == HR_DISC_HRS_SVC || disc_stage == HR_DISC_HRS_CHRC ||
		    disc_stage == HR_DISC_HRS_CCC) {
			printk("[HR][WARN] HRS discovery incomplete at stage %d\n", (int)disc_stage);
			disc_stage = HR_DISC_BAS_SVC;
			advance_to_bas = true;
		} else {
			disc_stage = HR_DISC_DONE;
		}
		(void)k_mutex_unlock(&hr_mutex);

		if (advance_to_bas) {
			(void)k_work_submit(&hr_gatt_step_work);
		}
		return BT_GATT_ITER_STOP;
	}

	(void)k_mutex_lock(&hr_mutex, K_FOREVER);
	enum hr_disc_stage stage = disc_stage;
	(void)k_mutex_unlock(&hr_mutex);

	if (stage == HR_DISC_HRS_SVC) {
		const struct bt_gatt_service_val *svc =
			(const struct bt_gatt_service_val *)attr->user_data;

		(void)k_mutex_lock(&hr_mutex, K_FOREVER);
		hrs_end_handle = (svc != NULL) ? svc->end_handle : BT_ATT_LAST_ATTRIBUTE_HANDLE;
		disc_params.start_handle = attr->handle + 1U;
		disc_params.end_handle = hrs_end_handle;
		disc_stage = HR_DISC_HRS_CHRC;
		(void)k_mutex_unlock(&hr_mutex);

		(void)k_work_submit(&hr_gatt_step_work);
		return BT_GATT_ITER_STOP;
	}

	if (stage == HR_DISC_HRS_CHRC) {
		uint16_t val_h = bt_gatt_attr_value_handle(attr);

		(void)k_mutex_lock(&hr_mutex, K_FOREVER);
		hrs_sub_params.value_handle = val_h;
		disc_params.start_handle = val_h + 1U;
		disc_params.end_handle = hrs_end_handle;
		disc_stage = HR_DISC_HRS_CCC;
		(void)k_mutex_unlock(&hr_mutex);

		(void)k_work_submit(&hr_gatt_step_work);
		return BT_GATT_ITER_STOP;
	}

	if (stage == HR_DISC_HRS_CCC) {
		hrs_sub_params.ccc_handle = attr->handle;
		hrs_sub_params.notify = hr_notify_cb;
		hrs_sub_params.subscribe = hrs_subscribe_cb;
		hrs_sub_params.value = BT_GATT_CCC_NOTIFY;
#if defined(CONFIG_BT_SMP)
		hrs_sub_params.min_security = BT_SECURITY_L1;
#endif
		atomic_clear(hrs_sub_params.flags);
		atomic_set_bit(hrs_sub_params.flags, BT_GATT_SUBSCRIBE_FLAG_VOLATILE);

		int err = bt_gatt_subscribe(conn, &hrs_sub_params);

		if (err != 0 && err != -EALREADY) {
			printk("[HR][ERR] HRS subscribe failed (%d)\n", err);
			(void)k_mutex_lock(&hr_mutex, K_FOREVER);
			disc_stage = HR_DISC_BAS_SVC;
			(void)k_mutex_unlock(&hr_mutex);
			(void)k_work_submit(&hr_gatt_step_work);
		}
		return BT_GATT_ITER_STOP;
	}

	if (stage == HR_DISC_BAS_SVC) {
		const struct bt_gatt_service_val *svc =
			(const struct bt_gatt_service_val *)attr->user_data;

		(void)k_mutex_lock(&hr_mutex, K_FOREVER);
		bas_end_handle = (svc != NULL) ? svc->end_handle : BT_ATT_LAST_ATTRIBUTE_HANDLE;
		disc_params.start_handle = attr->handle + 1U;
		disc_params.end_handle = bas_end_handle;
		disc_stage = HR_DISC_BAS_CHRC;
		(void)k_mutex_unlock(&hr_mutex);

		(void)k_work_submit(&hr_gatt_step_work);
		return BT_GATT_ITER_STOP;
	}

	if (stage == HR_DISC_BAS_CHRC) {
		const struct bt_gatt_chrc *chrc = (const struct bt_gatt_chrc *)attr->user_data;
		uint16_t val_h = bt_gatt_attr_value_handle(attr);

		(void)k_mutex_lock(&hr_mutex, K_FOREVER);
		bas_val_handle = val_h;
		bas_can_notify = (chrc != NULL) && ((chrc->properties & BT_GATT_CHRC_NOTIFY) != 0U);
		bas_sub_params.value_handle = val_h;
		disc_params.start_handle = val_h + 1U;
		disc_params.end_handle = bas_end_handle;
		(void)k_mutex_unlock(&hr_mutex);

		/* Immediately read initial battery level (chaining to CCC subscribe in bas_read_cb) */
		memset(&bas_read_params, 0, sizeof(bas_read_params));
		bas_read_params.func = bas_read_cb;
		bas_read_params.handle_count = 1U;
		bas_read_params.single.handle = val_h;
		bas_read_params.single.offset = 0U;

		int err = bt_gatt_read(conn, &bas_read_params);

		if (err != 0) {
			printk("[HR][WARN] BAS initial read failed (%d)\n", err);
			(void)k_mutex_lock(&hr_mutex, K_FOREVER);
			disc_stage = HR_DISC_DONE;
			(void)k_mutex_unlock(&hr_mutex);
		}
		return BT_GATT_ITER_STOP;
	}

	if (stage == HR_DISC_BAS_CCC) {
		bas_sub_params.ccc_handle = attr->handle;
		bas_sub_params.notify = bas_notify_cb;
		bas_sub_params.subscribe = bas_subscribe_cb;
		bas_sub_params.value = BT_GATT_CCC_NOTIFY;
#if defined(CONFIG_BT_SMP)
		bas_sub_params.min_security = BT_SECURITY_L1;
#endif
		atomic_clear(bas_sub_params.flags);
		atomic_set_bit(bas_sub_params.flags, BT_GATT_SUBSCRIBE_FLAG_VOLATILE);

		int err = bt_gatt_subscribe(conn, &bas_sub_params);

		if (err != 0 && err != -EALREADY) {
			printk("[HR][WARN] BAS subscribe failed (%d); using periodic poll\n", err);
			(void)k_mutex_lock(&hr_mutex, K_FOREVER);
			disc_stage = HR_DISC_DONE;
			(void)k_mutex_unlock(&hr_mutex);
			(void)k_work_reschedule(&hr_bas_poll_work, K_MSEC(HR_BAS_POLL_PERIOD_MS));
		}
		return BT_GATT_ITER_STOP;
	}

	return BT_GATT_ITER_STOP;
}

static void hr_gatt_step_work_fn(struct k_work *work)
{
	ARG_UNUSED(work);

	(void)k_mutex_lock(&hr_mutex, K_FOREVER);
	struct bt_conn *conn = (hr_conn != NULL && hr_state == WATCH_HR_STATE_CONNECTED)
		? bt_conn_ref(hr_conn)
		: NULL;
	enum hr_disc_stage stage = disc_stage;
	uint16_t start_h = disc_params.start_handle;
	uint16_t end_h = disc_params.end_handle;
	(void)k_mutex_unlock(&hr_mutex);

	if (conn == NULL || stage == HR_DISC_NONE || stage == HR_DISC_DONE) {
		if (conn != NULL) {
			bt_conn_unref(conn);
		}
		return;
	}

	memset(&disc_params, 0, sizeof(disc_params));
	disc_params.func = hr_gatt_discover_cb;

	switch (stage) {
	case HR_DISC_HRS_SVC:
		memcpy(&disc_uuid, BT_UUID_HRS, sizeof(disc_uuid));
		disc_params.uuid = &disc_uuid.uuid;
		disc_params.start_handle = BT_ATT_FIRST_ATTRIBUTE_HANDLE;
		disc_params.end_handle = BT_ATT_LAST_ATTRIBUTE_HANDLE;
		disc_params.type = BT_GATT_DISCOVER_PRIMARY;
		break;
	case HR_DISC_HRS_CHRC:
		memcpy(&disc_uuid, BT_UUID_HRS_MEASUREMENT, sizeof(disc_uuid));
		disc_params.uuid = &disc_uuid.uuid;
		disc_params.start_handle = start_h;
		disc_params.end_handle = end_h;
		disc_params.type = BT_GATT_DISCOVER_CHARACTERISTIC;
		break;
	case HR_DISC_HRS_CCC:
		memcpy(&disc_uuid, BT_UUID_GATT_CCC, sizeof(disc_uuid));
		disc_params.uuid = &disc_uuid.uuid;
		disc_params.start_handle = start_h;
		disc_params.end_handle = end_h;
		disc_params.type = BT_GATT_DISCOVER_DESCRIPTOR;
		break;
	case HR_DISC_BAS_SVC:
		memcpy(&disc_uuid, BT_UUID_BAS, sizeof(disc_uuid));
		disc_params.uuid = &disc_uuid.uuid;
		disc_params.start_handle = BT_ATT_FIRST_ATTRIBUTE_HANDLE;
		disc_params.end_handle = BT_ATT_LAST_ATTRIBUTE_HANDLE;
		disc_params.type = BT_GATT_DISCOVER_PRIMARY;
		break;
	case HR_DISC_BAS_CHRC:
		memcpy(&disc_uuid, BT_UUID_BAS_BATTERY_LEVEL, sizeof(disc_uuid));
		disc_params.uuid = &disc_uuid.uuid;
		disc_params.start_handle = start_h;
		disc_params.end_handle = end_h;
		disc_params.type = BT_GATT_DISCOVER_CHARACTERISTIC;
		break;
	case HR_DISC_BAS_CCC:
		memcpy(&disc_uuid, BT_UUID_GATT_CCC, sizeof(disc_uuid));
		disc_params.uuid = &disc_uuid.uuid;
		disc_params.start_handle = start_h;
		disc_params.end_handle = end_h;
		disc_params.type = BT_GATT_DISCOVER_DESCRIPTOR;
		break;
	default:
		bt_conn_unref(conn);
		return;
	}

	int err = bt_gatt_discover(conn, &disc_params);

	if (err != 0) {
		printk("[HR][ERR] GATT discover stage %d failed (%d)\n", (int)stage, err);
		(void)k_mutex_lock(&hr_mutex, K_FOREVER);
		disc_stage = HR_DISC_DONE;
		(void)k_mutex_unlock(&hr_mutex);
	}
	bt_conn_unref(conn);
}

/* =========================================================================
 * BLE Central Scanning (Filters for Heart Rate Service 0x180D + SCAN_RSP Names)
 * ========================================================================= */
struct hr_ad_parsed {
	bool has_hrs;
	char name[HR_DEVICE_NAME_CAP];
};

static bool hr_ad_parse_cb(struct bt_data *data, void *user_data)
{
	struct hr_ad_parsed *out = (struct hr_ad_parsed *)user_data;

	switch (data->type) {
	case BT_DATA_UUID16_SOME:
	case BT_DATA_UUID16_ALL:
		if ((data->data_len % sizeof(uint16_t)) == 0U) {
			for (uint8_t i = 0U; i < data->data_len; i += (uint8_t)sizeof(uint16_t)) {
				uint16_t u16 = sys_get_le16(&data->data[i]);

				if (u16 == BT_UUID_HRS_VAL) {
					out->has_hrs = true;
					break;
				}
			}
		}
		break;
	case BT_DATA_NAME_COMPLETE:
	case BT_DATA_NAME_SHORTENED:
		if (data->data_len > 0U &&
		    (data->type == BT_DATA_NAME_COMPLETE || out->name[0] == '\0')) {
			size_t copy_len = MIN((size_t)data->data_len, sizeof(out->name) - 1U);

			memcpy(out->name, data->data, copy_len);
			out->name[copy_len] = '\0';
		}
		break;
	default:
		break;
	}
	return true;
}

static void hr_scan_cb(const bt_addr_le_t *addr, int8_t rssi, uint8_t adv_type,
		       struct net_buf_simple *ad)
{
	bool is_connectable = (adv_type == BT_GAP_ADV_TYPE_ADV_IND ||
			       adv_type == BT_GAP_ADV_TYPE_ADV_DIRECT_IND ||
			       adv_type == BT_GAP_ADV_TYPE_EXT_ADV);
	bool is_scan_rsp = (adv_type == BT_GAP_ADV_TYPE_SCAN_RSP);

	if (!is_connectable && !is_scan_rsp) {
		return;
	}

	struct hr_ad_parsed parsed;

	memset(&parsed, 0, sizeof(parsed));
	bt_data_parse(ad, hr_ad_parse_cb, &parsed);

	if (is_connectable && !parsed.has_hrs) {
		/* Also accept if it matches our saved HR sensor address (some sensors put 0x180D in scan rsp) */
		(void)k_mutex_lock(&hr_mutex, K_FOREVER);
		bool matches_saved = (saved_sensor.valid != 0U &&
				      bt_addr_le_cmp(addr, &saved_sensor.addr) == 0);
		(void)k_mutex_unlock(&hr_mutex);
		if (!matches_saved) {
			return;
		}
	}

	if (is_scan_rsp && !parsed.has_hrs && parsed.name[0] == '\0') {
		return;
	}

	int64_t now_ms = k_uptime_get();
	bool urgent_pub = false;

	(void)k_mutex_lock(&hr_mutex, K_FOREVER);
	if (!hr_scan_active) {
		(void)k_mutex_unlock(&hr_mutex);
		return;
	}

	int found_idx = -1;

	for (size_t i = 0U; i < scan_count; i++) {
		if (addr_matches_scan_entry(addr, &scan_list[i])) {
			found_idx = (int)i;
			break;
		}
	}

	if (found_idx >= 0) {
		struct hr_scan_device *d = &scan_list[found_idx];

		if (!d->seen_in_scan) {
			d->seen_in_scan = true;
			urgent_pub = true;
		}
		d->rssi_dbm = rssi;
		if (parsed.name[0] != '\0' && strcmp(d->name, parsed.name) != 0) {
			snprintf(d->name, sizeof(d->name), "%s", parsed.name);
			urgent_pub = true;
		}
	} else if (parsed.has_hrs) {
		size_t slot = scan_count;

		if (slot >= HR_SCAN_MAX_DEVICES) {
			/* Replace weakest non-saved entry if new device has stronger RSSI */
			int weakest = -1;
			int8_t weakest_rssi = 127;

			for (size_t i = 0U; i < scan_count; i++) {
				if (!scan_list[i].is_saved && scan_list[i].rssi_dbm < weakest_rssi) {
					weakest_rssi = scan_list[i].rssi_dbm;
					weakest = (int)i;
				}
			}
			if (weakest < 0 || rssi <= weakest_rssi) {
				(void)k_mutex_unlock(&hr_mutex);
				return;
			}
			slot = (size_t)weakest;
		} else {
			scan_count++;
		}

		struct hr_scan_device *d = &scan_list[slot];

		memset(d, 0, sizeof(*d));
		fill_scan_entry_addr(d, addr);
		d->rssi_dbm = rssi;
		d->seen_in_scan = true;
		d->is_saved = (saved_sensor.valid != 0U &&
			       bt_addr_le_cmp(addr, &saved_sensor.addr) == 0);
		if (parsed.name[0] != '\0') {
			snprintf(d->name, sizeof(d->name), "%s", parsed.name);
		} else if (d->is_saved && saved_sensor.name[0] != '\0') {
			snprintf(d->name, sizeof(d->name), "%s", saved_sensor.name);
		} else {
			size_t n = MIN(strlen(d->addr_str), sizeof(d->name) - 1U);

			memcpy(d->name, d->addr_str, n);
			d->name[n] = '\0';
		}
		urgent_pub = true;
		printk("[HR] Found HRS monitor: %s (%s, %d dBm)\n",
		       d->name, d->addr_str, (int)rssi);
	}

	if (urgent_pub || (now_ms - last_scan_pub_ms) >= 500LL) {
		last_scan_pub_ms = now_ms;
		publish_hr_locked();
	}
	(void)k_mutex_unlock(&hr_mutex);
}

/* =========================================================================
 * BLE Central Connection Lifecycle Callbacks & Workers
 * ========================================================================= */
static bool is_central_hr_conn(struct bt_conn *conn)
{
	if (conn == NULL) {
		return false;
	}
	(void)k_mutex_lock(&hr_mutex, K_FOREVER);
	bool match = (conn == hr_conn);
	(void)k_mutex_unlock(&hr_mutex);

	if (match) {
		return true;
	}

	struct bt_conn_info info;

	if (bt_conn_get_info(conn, &info) == 0 && info.role == BT_CONN_ROLE_CENTRAL) {
		return true;
	}
	return false;
}

static bool should_continue_reconn_locked(int64_t now_ms)
{
	if (hr_user_disconnecting || !hr_reconn_active || !has_target ||
	    !ble_mgr_is_controller_enabled()) {
		return false;
	}
	if (sports_mgr_is_active()) {
		/* Never give up reconnecting while a sports workout is active */
		return true;
	}
	/* Outside a workout, keep retrying for up to 3 minutes after link loss */
	return (now_ms < hr_reconn_deadline_ms);
}

static void on_hr_bt_connected(struct bt_conn *conn, uint8_t err)
{
	if (!is_central_hr_conn(conn)) {
		return;
	}

	(void)k_work_cancel_delayable(&hr_conn_timeout_work);

	if (err != 0U) {
		printk("[HR][ERR] Central connect failed (0x%02x)\n", err);
		bool schedule_reconn = false;
		uint32_t delay_ms = HR_RECONN_RETRY_DELAY_MS;
		int64_t now_ms = k_uptime_get();

		(void)k_mutex_lock(&hr_mutex, K_FOREVER);
		if (hr_conn != NULL) {
			bt_conn_unref(hr_conn);
			hr_conn = NULL;
		}
		hr_state = WATCH_HR_STATE_DISCONNECTED;
		cur_bpm = 0U;
		cur_batt_pct = WATCH_HR_BATT_UNKNOWN;
		beat_period_ms = 0U;
		if (should_continue_reconn_locked(now_ms)) {
			schedule_reconn = true;
			delay_ms = (hr_reconn_attempts == 0U)
				? HR_RECONN_INITIAL_DELAY_MS
				: HR_RECONN_RETRY_DELAY_MS;
		} else {
			hr_reconn_active = false;
			hr_reconn_deadline_ms = 0LL;
		}
		publish_hr_locked();
		(void)k_mutex_unlock(&hr_mutex);

		if (schedule_reconn) {
			(void)k_work_reschedule(&hr_reconn_work, K_MSEC(delay_ms));
		}
		return;
	}

	struct bt_conn_info info;

	if (bt_conn_get_info(conn, &info) == 0) {
		printk("[HR] Connected to %s (int=%u.%02u ms, lat=%u, to=%u ms)\n",
		       target_name[0] ? target_name : "HR Sensor",
		       (unsigned int)(info.le.interval_us / 1000U),
		       (unsigned int)((info.le.interval_us % 1000U) / 10U),
		       (unsigned int)info.le.latency,
		       (unsigned int)info.le.timeout * 10U);
	} else {
		printk("[HR] Connected to %s\n", target_name[0] ? target_name : "HR Sensor");
	}

	(void)k_mutex_lock(&hr_mutex, K_FOREVER);
	if (hr_conn == NULL) {
		hr_conn = bt_conn_ref(conn);
	}
	hr_state = WATCH_HR_STATE_CONNECTED;
	hr_user_disconnecting = false;
	hr_reconn_active = false;
	hr_reconn_deadline_ms = 0LL;
	hr_reconn_attempts = 0U;
	cur_bpm = 0U;
	cur_batt_pct = WATCH_HR_BATT_UNKNOWN;
	cur_contact_supported = false;
	cur_contact_detected = false;
	beat_period_ms = 0U;
	disc_stage = HR_DISC_HRS_SVC;
	hrs_end_handle = BT_ATT_LAST_ATTRIBUTE_HANDLE;
	bas_end_handle = BT_ATT_LAST_ATTRIBUTE_HANDLE;
	bas_val_handle = 0U;
	bas_can_notify = false;
	publish_hr_locked();
	(void)k_mutex_unlock(&hr_mutex);

	(void)k_work_submit(&hr_gatt_step_work);
}

static void on_hr_bt_disconnected(struct bt_conn *conn, uint8_t reason)
{
	if (!is_central_hr_conn(conn)) {
		return;
	}

	(void)k_work_cancel_delayable(&hr_conn_timeout_work);
	(void)k_work_cancel_delayable(&hr_stale_work);
	(void)k_work_cancel_delayable(&hr_bas_poll_work);

	bool schedule_reconn = false;
	bool in_workout = false;
	int64_t now_ms = k_uptime_get();

	(void)k_mutex_lock(&hr_mutex, K_FOREVER);
	bool was_user = hr_user_disconnecting;

	hr_user_disconnecting = false;
	if (hr_conn != NULL) {
		bt_conn_unref(hr_conn);
		hr_conn = NULL;
	}
	hr_state = WATCH_HR_STATE_DISCONNECTED;
	disc_stage = HR_DISC_NONE;
	cur_bpm = 0U;
	cur_batt_pct = WATCH_HR_BATT_UNKNOWN;
	cur_contact_supported = false;
	cur_contact_detected = false;
	cur_rssi_dbm = -127;
	beat_period_ms = 0U;

	/*
	 * Unexpected link drop:
	 *   - Active workout : retry continuously without attempt cap
	 *   - Idle (no workout): retry repeatedly for up to 3 minutes
	 */
	if (!was_user && has_target && ble_mgr_is_controller_enabled()) {
		hr_reconn_active = true;
		hr_reconn_deadline_ms = now_ms + HR_RECONN_IDLE_WINDOW_MS;
		hr_reconn_attempts = 0U;
		schedule_reconn = true;
		in_workout = sports_mgr_is_active();
	} else {
		hr_reconn_active = false;
		hr_reconn_deadline_ms = 0LL;
	}
	publish_hr_locked();
	(void)k_mutex_unlock(&hr_mutex);

	printk("[HR] Disconnected (reason=0x%02x, reconn=%u, workout=%u)\n",
	       reason, schedule_reconn ? 1U : 0U, in_workout ? 1U : 0U);

	if (schedule_reconn) {
		(void)k_work_reschedule(&hr_reconn_work, K_MSEC(HR_RECONN_INITIAL_DELAY_MS));
	}
}

static bool on_hr_le_param_req(struct bt_conn *conn, struct bt_le_conn_param *param)
{
	if (!is_central_hr_conn(conn) || param == NULL) {
		return true;
	}

	/*
	 * Reject peer requests that would shrink supervision timeout below 8 s
	 * or introduce excessive peripheral latency, preserving our hardened 10 s timeout.
	 */
	if (param->timeout < HR_CONN_MIN_TIMEOUT_10MS || param->latency > 4U) {
		printk("[HR] Rejecting weak peer conn params (int=%u..%u lat=%u to=%u ms)\n",
		       (unsigned int)param->interval_min,
		       (unsigned int)param->interval_max,
		       (unsigned int)param->latency,
		       (unsigned int)param->timeout * 10U);
		return false;
	}
	return true;
}

static void on_hr_le_param_updated(struct bt_conn *conn, uint16_t interval,
				   uint16_t latency, uint16_t timeout)
{
	if (!is_central_hr_conn(conn)) {
		return;
	}
	printk("[HR] Conn params updated: int=%u.%02u ms, lat=%u, to=%u ms\n",
	       (unsigned int)((interval * 125U) / 100U),
	       (unsigned int)((interval * 125U) % 100U),
	       (unsigned int)latency,
	       (unsigned int)timeout * 10U);
}

BT_CONN_CB_DEFINE(hr_bt_conn_cbs) = {
	.connected = on_hr_bt_connected,
	.disconnected = on_hr_bt_disconnected,
	.le_param_req = on_hr_le_param_req,
	.le_param_updated = on_hr_le_param_updated,
};

static int start_connect_addr(const bt_addr_le_t *addr, const char *name, int8_t rssi)
{
	if (addr == NULL) {
		return -EINVAL;
	}

	int en_err = ble_mgr_ensure_enabled_for_central();

	if (en_err != 0) {
		return en_err;
	}

	/* Stop active scan before initiating central connection */
	hr_mgr_stop_scan();
	(void)k_work_cancel_delayable(&hr_reconn_work);

	(void)k_mutex_lock(&hr_mutex, K_FOREVER);
	if (hr_conn != NULL) {
		struct bt_conn *old = hr_conn;

		hr_user_disconnecting = true;
		(void)k_mutex_unlock(&hr_mutex);
		(void)bt_conn_disconnect(old, BT_HCI_ERR_REMOTE_USER_TERM_CONN);
		return -EBUSY;
	}

	target_addr = *addr;
	has_target = true;
	if (name != NULL && name[0] != '\0') {
		snprintf(target_name, sizeof(target_name), "%s", name);
	} else {
		format_bt_addr(addr, target_name, sizeof(target_name));
	}
	cur_rssi_dbm = rssi;
	hr_user_disconnecting = false;
	hr_state = WATCH_HR_STATE_CONNECTING;
	publish_hr_locked();
	(void)k_mutex_unlock(&hr_mutex);

	/* Hardened 30..60 ms interval, 0 latency, 10 s supervision timeout for reliable HRS */
	struct bt_le_conn_param conn_param = BT_LE_CONN_PARAM_INIT(
		HR_CONN_INT_MIN_1P25MS, HR_CONN_INT_MAX_1P25MS,
		HR_CONN_LATENCY, HR_CONN_TIMEOUT_10MS);
	struct bt_conn *new_conn = NULL;
	int err = bt_conn_le_create(addr, BT_CONN_LE_CREATE_CONN, &conn_param, &new_conn);

	if (err != 0) {
		printk("[HR][ERR] bt_conn_le_create failed (%d)\n", err);
		(void)k_mutex_lock(&hr_mutex, K_FOREVER);
		hr_state = WATCH_HR_STATE_DISCONNECTED;
		publish_hr_locked();
		(void)k_mutex_unlock(&hr_mutex);
		return err;
	}

	(void)k_mutex_lock(&hr_mutex, K_FOREVER);
	hr_conn = new_conn; /* bt_conn_le_create hands over 1 ref */
	(void)k_mutex_unlock(&hr_mutex);

	(void)k_work_reschedule(&hr_conn_timeout_work, K_MSEC(HR_CONN_TIMEOUT_MS));
	printk("[HR] Connecting to %s...\n", target_name);
	return 0;
}

static void hr_scan_timeout_work_fn(struct k_work *work)
{
	ARG_UNUSED(work);
	printk("[HR] Scan timeout (%u s)\n", HR_SCAN_TIMEOUT_MS / 1000U);
	hr_mgr_stop_scan();
}

static void hr_conn_timeout_work_fn(struct k_work *work)
{
	ARG_UNUSED(work);

	(void)k_mutex_lock(&hr_mutex, K_FOREVER);
	struct bt_conn *conn = (hr_conn != NULL && hr_state == WATCH_HR_STATE_CONNECTING)
		? bt_conn_ref(hr_conn)
		: NULL;
	(void)k_mutex_unlock(&hr_mutex);

	if (conn != NULL) {
		printk("[HR] Connect timed out; cancelling\n");
		(void)bt_conn_disconnect(conn, BT_HCI_ERR_REMOTE_USER_TERM_CONN);
		bt_conn_unref(conn);
	}
}

static void hr_stale_work_fn(struct k_work *work)
{
	ARG_UNUSED(work);

	(void)k_mutex_lock(&hr_mutex, K_FOREVER);
	if (hr_state == WATCH_HR_STATE_CONNECTED &&
	    (k_uptime_get() - last_hr_rx_ms) >= (int64_t)HR_STALE_TIMEOUT_MS) {
		cur_bpm = 0U;
		beat_period_ms = 0U;
		publish_hr_locked();
	}
	(void)k_mutex_unlock(&hr_mutex);
}

static void hr_bas_poll_work_fn(struct k_work *work)
{
	ARG_UNUSED(work);

	(void)k_mutex_lock(&hr_mutex, K_FOREVER);
	struct bt_conn *conn = (hr_conn != NULL &&
				hr_state == WATCH_HR_STATE_CONNECTED &&
				bas_val_handle > 0U)
		? bt_conn_ref(hr_conn)
		: NULL;
	uint16_t val_h = bas_val_handle;
	(void)k_mutex_unlock(&hr_mutex);

	if (conn == NULL) {
		return;
	}

	memset(&bas_read_params, 0, sizeof(bas_read_params));
	bas_read_params.func = bas_read_cb;
	bas_read_params.handle_count = 1U;
	bas_read_params.single.handle = val_h;
	bas_read_params.single.offset = 0U;

	if (bt_gatt_read(conn, &bas_read_params) != 0) {
		(void)k_work_reschedule(&hr_bas_poll_work, K_MSEC(HR_BAS_POLL_PERIOD_MS));
	}
	bt_conn_unref(conn);
}

static void hr_reconn_work_fn(struct k_work *work)
{
	ARG_UNUSED(work);

	if (!ble_mgr_is_controller_enabled()) {
		(void)k_mutex_lock(&hr_mutex, K_FOREVER);
		hr_reconn_active = false;
		hr_reconn_deadline_ms = 0LL;
		(void)k_mutex_unlock(&hr_mutex);
		return;
	}

	bt_addr_le_t addr_copy;
	char name_copy[HR_DEVICE_NAME_CAP];
	uint32_t attempt = 0U;
	bool in_workout = false;
	int64_t now_ms = k_uptime_get();
	int64_t rem_s = 0LL;

	(void)k_mutex_lock(&hr_mutex, K_FOREVER);
	if (hr_state != WATCH_HR_STATE_DISCONNECTED) {
		(void)k_mutex_unlock(&hr_mutex);
		return;
	}
	if (!should_continue_reconn_locked(now_ms)) {
		hr_reconn_active = false;
		hr_reconn_deadline_ms = 0LL;
		publish_hr_locked();
		(void)k_mutex_unlock(&hr_mutex);
		printk("[HR] Auto-reconnect window ended\n");
		return;
	}
	hr_reconn_attempts++;
	attempt = hr_reconn_attempts;
	in_workout = sports_mgr_is_active();
	if (hr_reconn_deadline_ms > now_ms) {
		rem_s = (hr_reconn_deadline_ms - now_ms) / 1000LL;
	}
	addr_copy = target_addr;
	snprintf(name_copy, sizeof(name_copy), "%s", target_name);
	(void)k_mutex_unlock(&hr_mutex);

	if (in_workout) {
		printk("[HR] Workout reconnect attempt #%u -> %s\n",
		       (unsigned int)attempt, name_copy);
	} else {
		printk("[HR] Reconnect attempt #%u (%llds left) -> %s\n",
		       (unsigned int)attempt, (long long)rem_s, name_copy);
	}

	int err = start_connect_addr(&addr_copy, name_copy, -127);

	if (err != 0) {
		bool retry_again = false;

		(void)k_mutex_lock(&hr_mutex, K_FOREVER);
		retry_again = should_continue_reconn_locked(k_uptime_get());
		if (!retry_again) {
			hr_reconn_active = false;
			hr_reconn_deadline_ms = 0LL;
		}
		(void)k_mutex_unlock(&hr_mutex);

		if (retry_again) {
			(void)k_work_reschedule(&hr_reconn_work,
						K_MSEC(HR_RECONN_RETRY_DELAY_MS));
		}
	}
}

/* =========================================================================
 * Public API
 * ========================================================================= */
int hr_mgr_init(void)
{
	memset(&saved_sensor, 0, sizeof(saved_sensor));

	if (IS_ENABLED(CONFIG_SETTINGS)) {
		struct persisted_hr_sensor loaded;

		if (settings_load_one(HR_SENSOR_SETTINGS_KEY, &loaded, sizeof(loaded)) ==
		    (ssize_t)sizeof(loaded) && loaded.valid == 1U) {
			loaded.name[sizeof(loaded.name) - 1U] = '\0';
			saved_sensor = loaded;
			printk("[HR] Loaded saved sensor: %s\n", saved_sensor.name);
		}
	}

	(void)k_mutex_lock(&hr_mutex, K_FOREVER);
	publish_hr_locked();
	(void)k_mutex_unlock(&hr_mutex);
	return 0;
}

int hr_mgr_start_scan(void)
{
	int en_err = ble_mgr_ensure_enabled_for_central();

	if (en_err != 0) {
		return en_err;
	}

	(void)k_work_cancel_delayable(&hr_reconn_work);

	(void)k_mutex_lock(&hr_mutex, K_FOREVER);
	if (hr_state == WATCH_HR_STATE_CONNECTED || hr_state == WATCH_HR_STATE_CONNECTING) {
		(void)k_mutex_unlock(&hr_mutex);
		return -EBUSY;
	}
	hr_reconn_active = false;
	hr_reconn_deadline_ms = 0LL;
	if (hr_scan_active) {
		(void)k_mutex_unlock(&hr_mutex);
		(void)k_work_reschedule(&hr_scan_timeout_work, K_MSEC(HR_SCAN_TIMEOUT_MS));
		return 0;
	}

	/* Seed scan list with remembered HR sensor at slot 0 for instant quick-reconnect */
	memset(scan_list, 0, sizeof(scan_list));
	scan_count = 0U;
	if (saved_sensor.valid != 0U) {
		struct hr_scan_device *d = &scan_list[0];

		fill_scan_entry_addr(d, &saved_sensor.addr);
		snprintf(d->name, sizeof(d->name), "%s",
			 (saved_sensor.name[0] != '\0') ? saved_sensor.name : d->addr_str);
		d->rssi_dbm = -127;
		d->is_saved = true;
		d->seen_in_scan = false;
		scan_count = 1U;
	}
	hr_scan_active = true;
	hr_state = WATCH_HR_STATE_SCANNING;
	last_scan_pub_ms = k_uptime_get();
	publish_hr_locked();
	(void)k_mutex_unlock(&hr_mutex);

	/* Active 1M PHY scan without duplicate filtering so both ADV_IND (0x180D) & SCAN_RSP (name) arrive */
	struct bt_le_scan_param scan_param = {
		.type     = BT_LE_SCAN_TYPE_ACTIVE,
		.options  = BT_LE_SCAN_OPT_NONE,
		.interval = BT_GAP_SCAN_FAST_INTERVAL,
		.window   = BT_GAP_SCAN_FAST_WINDOW,
	};

	int err = bt_le_scan_start(&scan_param, hr_scan_cb);

	if (err != 0 && err != -EALREADY) {
		printk("[HR][ERR] bt_le_scan_start failed (%d)\n", err);
		(void)k_mutex_lock(&hr_mutex, K_FOREVER);
		hr_scan_active = false;
		hr_state = WATCH_HR_STATE_DISCONNECTED;
		publish_hr_locked();
		(void)k_mutex_unlock(&hr_mutex);
		return err;
	}

	(void)k_work_reschedule(&hr_scan_timeout_work, K_MSEC(HR_SCAN_TIMEOUT_MS));
	printk("[HR] Scanning for Heart Rate monitors (0x180D)...\n");
	return 0;
}

void hr_mgr_stop_scan(void)
{
	(void)k_work_cancel_delayable(&hr_scan_timeout_work);

	(void)k_mutex_lock(&hr_mutex, K_FOREVER);
	bool was_scanning = hr_scan_active;

	hr_scan_active = false;
	if (hr_state == WATCH_HR_STATE_SCANNING) {
		hr_state = WATCH_HR_STATE_DISCONNECTED;
		publish_hr_locked();
	}
	(void)k_mutex_unlock(&hr_mutex);

	if (was_scanning) {
		(void)bt_le_scan_stop();
		printk("[HR] Stopped HR scan\n");
	}
}

bool hr_mgr_is_scanning(void)
{
	(void)k_mutex_lock(&hr_mutex, K_FOREVER);
	bool s = hr_scan_active;
	(void)k_mutex_unlock(&hr_mutex);
	return s;
}

int hr_mgr_connect_index(size_t idx)
{
	bt_addr_le_t addr;
	char name[HR_DEVICE_NAME_CAP];
	int8_t rssi = -127;

	(void)k_mutex_lock(&hr_mutex, K_FOREVER);
	if (idx >= scan_count) {
		(void)k_mutex_unlock(&hr_mutex);
		return -EINVAL;
	}
	hr_reconn_active = false;
	hr_reconn_deadline_ms = 0LL;
	hr_reconn_attempts = 0U;
	addr.type = scan_list[idx].addr_type;
	memcpy(addr.a.val, scan_list[idx].addr_val, 6);
	snprintf(name, sizeof(name), "%s", scan_list[idx].name);
	rssi = scan_list[idx].rssi_dbm;
	(void)k_mutex_unlock(&hr_mutex);

	int err = start_connect_addr(&addr, name, rssi);

	if (err == 0 && sports_mgr_is_active()) {
		(void)k_mutex_lock(&hr_mutex, K_FOREVER);
		if (hr_state == WATCH_HR_STATE_CONNECTING) {
			hr_reconn_active = true;
			hr_reconn_deadline_ms = k_uptime_get() + HR_RECONN_IDLE_WINDOW_MS;
		}
		(void)k_mutex_unlock(&hr_mutex);
	}
	return err;
}

int hr_mgr_connect_saved(void)
{
	bt_addr_le_t addr;
	char name[HR_DEVICE_NAME_CAP];

	(void)k_mutex_lock(&hr_mutex, K_FOREVER);
	if (hr_state == WATCH_HR_STATE_CONNECTED || hr_state == WATCH_HR_STATE_CONNECTING) {
		(void)k_mutex_unlock(&hr_mutex);
		return 0;
	}
	if (has_target) {
		addr = target_addr;
		snprintf(name, sizeof(name), "%s", target_name);
	} else if (saved_sensor.valid != 0U) {
		addr = saved_sensor.addr;
		snprintf(name, sizeof(name), "%s",
			 (saved_sensor.name[0] != '\0') ? saved_sensor.name : "HR SENSOR");
	} else {
		(void)k_mutex_unlock(&hr_mutex);
		return -ENOENT;
	}
	hr_reconn_active = false;
	hr_reconn_deadline_ms = 0LL;
	hr_reconn_attempts = 0U;
	(void)k_mutex_unlock(&hr_mutex);

	int err = start_connect_addr(&addr, name, -127);

	if (err == 0 && sports_mgr_is_active()) {
		(void)k_mutex_lock(&hr_mutex, K_FOREVER);
		if (hr_state == WATCH_HR_STATE_CONNECTING) {
			hr_reconn_active = true;
			hr_reconn_deadline_ms = k_uptime_get() + HR_RECONN_IDLE_WINDOW_MS;
		}
		(void)k_mutex_unlock(&hr_mutex);
	}
	return err;
}

bool hr_mgr_is_reconnecting(void)
{
	(void)k_mutex_lock(&hr_mutex, K_FOREVER);
	bool active = hr_reconn_active && (hr_state == WATCH_HR_STATE_DISCONNECTED);
	(void)k_mutex_unlock(&hr_mutex);
	return active;
}

void hr_mgr_disconnect(void)
{
	hr_mgr_stop_scan();
	(void)k_work_cancel_delayable(&hr_conn_timeout_work);
	(void)k_work_cancel_delayable(&hr_stale_work);
	(void)k_work_cancel_delayable(&hr_bas_poll_work);
	(void)k_work_cancel_delayable(&hr_reconn_work);

	(void)k_mutex_lock(&hr_mutex, K_FOREVER);
	struct bt_conn *conn = (hr_conn != NULL) ? bt_conn_ref(hr_conn) : NULL;
	bool was_reconn = hr_reconn_active;

	hr_user_disconnecting = true;
	hr_reconn_active = false;
	hr_reconn_deadline_ms = 0LL;
	hr_reconn_attempts = 0U;
	if (conn == NULL && was_reconn) {
		publish_hr_locked();
	}
	(void)k_mutex_unlock(&hr_mutex);

	if (conn != NULL) {
		int err = bt_conn_disconnect(conn, BT_HCI_ERR_REMOTE_USER_TERM_CONN);

		bt_conn_unref(conn);
		if (err != 0) {
			/* Connection was already closed or cancelled */
			(void)k_mutex_lock(&hr_mutex, K_FOREVER);
			if (hr_conn != NULL) {
				bt_conn_unref(hr_conn);
				hr_conn = NULL;
			}
			hr_state = WATCH_HR_STATE_DISCONNECTED;
			cur_bpm = 0U;
			cur_batt_pct = WATCH_HR_BATT_UNKNOWN;
			beat_period_ms = 0U;
			publish_hr_locked();
			(void)k_mutex_unlock(&hr_mutex);
		}
	}
}

void hr_mgr_on_ble_disabling(void)
{
	(void)k_work_cancel_delayable(&hr_scan_timeout_work);
	(void)k_work_cancel_delayable(&hr_conn_timeout_work);
	(void)k_work_cancel_delayable(&hr_stale_work);
	(void)k_work_cancel_delayable(&hr_bas_poll_work);
	(void)k_work_cancel_delayable(&hr_reconn_work);

	(void)k_mutex_lock(&hr_mutex, K_FOREVER);
	bool was_scanning = hr_scan_active;
	struct bt_conn *conn = hr_conn;

	hr_scan_active = false;
	hr_user_disconnecting = true;
	hr_reconn_active = false;
	hr_reconn_deadline_ms = 0LL;
	hr_reconn_attempts = 0U;
	hr_conn = NULL;
	hr_state = WATCH_HR_STATE_DISCONNECTED;
	disc_stage = HR_DISC_NONE;
	cur_bpm = 0U;
	cur_batt_pct = WATCH_HR_BATT_UNKNOWN;
	cur_contact_supported = false;
	cur_contact_detected = false;
	cur_rssi_dbm = -127;
	beat_period_ms = 0U;
	publish_hr_locked();
	(void)k_mutex_unlock(&hr_mutex);

	if (was_scanning) {
		(void)bt_le_scan_stop();
	}
	if (conn != NULL) {
		(void)bt_conn_disconnect(conn, BT_HCI_ERR_REMOTE_USER_TERM_CONN);
		bt_conn_unref(conn);
	}
}

void hr_mgr_get_snapshot(struct watch_hr_msg *out)
{
	if (out == NULL) {
		return;
	}
	(void)k_mutex_lock(&hr_mutex, K_FOREVER);
	out->state = hr_state;
	out->bpm = cur_bpm;
	out->batt_pct = cur_batt_pct;
	out->contact_supported = cur_contact_supported;
	out->contact_detected = cur_contact_detected;
	out->rssi_dbm = cur_rssi_dbm;
	out->scan_count = (uint8_t)MIN(scan_count, (size_t)UINT8_MAX);
	(void)k_mutex_unlock(&hr_mutex);
}

size_t hr_mgr_get_scan_list(struct hr_scan_device *out, size_t max_out)
{
	if (out == NULL || max_out == 0U) {
		return 0U;
	}
	(void)k_mutex_lock(&hr_mutex, K_FOREVER);
	size_t n = MIN(scan_count, max_out);

	if (n > 0U) {
		memcpy(out, scan_list, n * sizeof(out[0]));
	}
	(void)k_mutex_unlock(&hr_mutex);
	return n;
}

void hr_mgr_get_connected_name(char *out, size_t cap)
{
	if (out == NULL || cap == 0U) {
		return;
	}
	(void)k_mutex_lock(&hr_mutex, K_FOREVER);
	if (target_name[0] != '\0') {
		snprintf(out, cap, "%s", target_name);
	} else if (saved_sensor.valid != 0U && saved_sensor.name[0] != '\0') {
		snprintf(out, cap, "%s", saved_sensor.name);
	} else {
		snprintf(out, cap, "HR SENSOR");
	}
	(void)k_mutex_unlock(&hr_mutex);
}

bool hr_mgr_has_saved_sensor(char *name_out, size_t cap)
{
	(void)k_mutex_lock(&hr_mutex, K_FOREVER);
	bool valid = (saved_sensor.valid != 0U);

	if (valid && name_out != NULL && cap > 0U) {
		snprintf(name_out, cap, "%s", saved_sensor.name);
	}
	(void)k_mutex_unlock(&hr_mutex);
	return valid;
}

bool hr_mgr_get_heart_flash_phase(uint32_t *next_toggle_ms_out)
{
	int64_t now_ms = k_uptime_get();

	(void)k_mutex_lock(&hr_mutex, K_FOREVER);
	bool connected = (hr_state == WATCH_HR_STATE_CONNECTED);
	uint16_t period = beat_period_ms;
	int64_t epoch = beat_epoch_ms;
	uint16_t bpm = cur_bpm;
	(void)k_mutex_unlock(&hr_mutex);

	if (!connected || period == 0U || bpm < 30U || bpm > 240U) {
		if (next_toggle_ms_out != NULL) {
			*next_toggle_ms_out = 0U;
		}
		return false;
	}

	uint32_t on_ms = CLAMP(((uint32_t)period * 35U) / 100U, 110U, 240U);
	int64_t elapsed = now_ms - epoch;

	if (elapsed < 0LL) {
		elapsed = 0LL;
	}
	uint32_t phase_ms = (uint32_t)(elapsed % (int64_t)period);

	if (phase_ms < on_ms) {
		if (next_toggle_ms_out != NULL) {
			*next_toggle_ms_out = on_ms - phase_ms;
		}
		return true;
	}
	if (next_toggle_ms_out != NULL) {
		*next_toggle_ms_out = (uint32_t)period - phase_ms;
	}
	return false;
}

const char *hr_mgr_state_str(enum watch_hr_state state)
{
	switch (state) {
	case WATCH_HR_STATE_SCANNING:     return "SCAN";
	case WATCH_HR_STATE_CONNECTING:   return "CONN...";
	case WATCH_HR_STATE_CONNECTED:    return "CON";
	case WATCH_HR_STATE_DISCONNECTED:
	default:                          return "OFF";
	}
}
