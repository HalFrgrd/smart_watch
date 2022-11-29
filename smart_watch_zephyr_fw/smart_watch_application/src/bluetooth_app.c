#include <zephyr/types.h>
#include <stddef.h>
#include <string.h>
#include <errno.h>
#include <stdlib.h>
#include <zephyr/sys/printk.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/zephyr.h>
#include <zephyr/logging/log.h>
LOG_MODULE_DECLARE(main_app_log);

#include <zephyr/bluetooth/bluetooth.h>
#include <zephyr/bluetooth/hci.h>
#include <zephyr/bluetooth/conn.h>
#include <zephyr/bluetooth/uuid.h>
#include <zephyr/bluetooth/gatt.h>
#include <zephyr/bluetooth/services/bas.h>
#include <zephyr/bluetooth/services/hrs.h>
#include <bluetooth/services/nus.h>

#include "gadgetbridge.h"
#include "user_interface_app.h"

static const struct bt_data advertising_data[] = {
	BT_DATA_BYTES(BT_DATA_FLAGS, (BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR)),
	BT_DATA_BYTES(BT_DATA_UUID16_ALL,
		      BT_UUID_16_ENCODE(BT_UUID_HRS_VAL),
		      BT_UUID_16_ENCODE(BT_UUID_BAS_VAL),
		      BT_UUID_16_ENCODE(BT_UUID_DIS_VAL))
};

static const struct bt_data scan_response_data[] = {
	BT_DATA_BYTES(BT_DATA_UUID128_ALL, BT_UUID_NUS_VAL),
};

static void connected(struct bt_conn *conn, uint8_t err){
	if (err) {
		LOG_ERR("Connection failed (err 0x%02x)\n", err);
        interface_set_bluetooth_info("ERR");
	} else {
		LOG_INF("Connected\n");
        interface_set_bluetooth_info("CONN");
	}
}

static void disconnected(struct bt_conn *conn, uint8_t reason){
    char addr[BT_ADDR_LE_STR_LEN];

	bt_addr_le_to_str(bt_conn_get_dst(conn), addr, sizeof(addr));

    interface_set_bluetooth_info("DSCN");
	LOG_INF("Disconnected: %s (reason %u)", addr, reason);
}

BT_CONN_CB_DEFINE(conn_callbacks) = {
	.connected = connected,
	.disconnected = disconnected,
};

static void bt_ready(void){
	int err;

	LOG_INF("Bluetooth initialized\n");

	err = bt_le_adv_start(BT_LE_ADV_CONN_NAME, advertising_data, ARRAY_SIZE(advertising_data), scan_response_data, ARRAY_SIZE(scan_response_data));
	if (err) {
		LOG_ERR("Advertising failed to start (err %d)\n", err);
		return;
	}

    interface_set_bluetooth_info("ADV");
	LOG_INF("Advertising successfully started\n");
}

static void auth_cancel(struct bt_conn *conn)
{
	char addr[BT_ADDR_LE_STR_LEN];

	bt_addr_le_to_str(bt_conn_get_dst(conn), addr, sizeof(addr));

	LOG_INF("Pairing cancelled: %s\n", addr);
}

static struct bt_conn_auth_cb auth_cb_display = {
	.cancel = auth_cancel,
};

static void bas_notify(void)
{
	uint8_t battery_level = bt_bas_get_battery_level();

	battery_level--;

	if (!battery_level) {
		battery_level = 100U;
	}

	bt_bas_set_battery_level(battery_level);
}

static void hrs_notify(void)
{
	static uint8_t heartrate = 90U;

	/* Heartrate measurements simulation */
	heartrate++;
	if (heartrate == 160U) {
		heartrate = 90U;
	}

	bt_hrs_notify(heartrate);
}


static void nus_receive_cb(struct bt_conn *conn, const uint8_t *const data, uint16_t len){
    static const char message_cutoff[] = " [CUT OFF]\"}\x0a";
    int8_t message_cutoff_length = strlen(message_cutoff);
    
    static uint8_t message_buffer[GADGETBRIDGE_MESSAGE_MAX_LEN];
    static uint16_t message_buffer_length = 0;

	char addr[BT_ADDR_LE_STR_LEN] = {0};
	bt_addr_le_to_str(bt_conn_get_dst(conn), addr, ARRAY_SIZE(addr));
	LOG_DBG("Received data from: %s", addr);
    LOG_HEXDUMP_DBG(data, len, "NUS data");

    if(message_buffer_length > 0 || data[0] == GADGETBRIDGE_START_FLAG){
        // add this part of the message
        // make sure the message isn't too long
        if(len+message_buffer_length+message_cutoff_length < GADGETBRIDGE_MESSAGE_MAX_LEN){
            memcpy(message_buffer + message_buffer_length, data, len);
            message_buffer_length += len;
        } else{
            int16_t length_from_data = GADGETBRIDGE_MESSAGE_MAX_LEN-message_buffer_length-message_cutoff_length;
            memcpy(message_buffer + message_buffer_length, data, length_from_data);
            message_buffer_length += length_from_data;
            // add the cutoff message
            memcpy(message_buffer + message_buffer_length, message_cutoff, message_cutoff_length);
            message_buffer_length += message_cutoff_length;
        }

        // see if we have a complete message
        if( (message_buffer_length > 1) && (message_buffer[message_buffer_length-1] == GADGETBRIDGE_END_FLAG)){
            LOG_DBG("Full gadgetbridge message of length %d", message_buffer_length);
            LOG_HEXDUMP_DBG(message_buffer, message_buffer_length, "Gadgetbridge message pieced together: ");
            
            // Submit the message for parsing on the work queue thread
            struct gadgetbridge_message_work *gb_work = malloc(sizeof(struct gadgetbridge_message_work));
            gb_work->message_buffer_length = message_buffer_length;
            gb_work->message_buffer = (char*) malloc(message_buffer_length*sizeof(char));
            strncpy(gb_work->message_buffer, message_buffer, message_buffer_length);
            k_work_init(&gb_work->work, parse_gadgetbridge_message);
            k_work_submit(&gb_work->work);

            // reset
            memset(message_buffer, 0, GADGETBRIDGE_MESSAGE_MAX_LEN);
            message_buffer_length = 0;
        } else {
            LOG_DBG("Not a full gadgetbridge message");
        }
    }
}


static struct bt_nus_cb nus_cb = {
	.received = nus_receive_cb,
};

static void send_command_data(char * data){
    uint16_t length = strlen(data);

    LOG_DBG("Ready to send data over BLE NUS");
    LOG_HEXDUMP_DBG(data, length, "NUS data to send:");

    if (bt_nus_send(NULL, data, length)) {
        LOG_WRN("Failed to send data over BLE connection");
    }
}


void bluetooth_init(void){
	int err;

	err = bt_enable(NULL);
	if (err) {
		LOG_ERR("Bluetooth init failed (err %d)\n", err);
		return;
	}

	bt_ready();

	bt_conn_auth_cb_register(&auth_cb_display);

    /* Heartrate measurements simulation */
    hrs_notify();
    /* Battery level simulation */
    bas_notify();
	
    err = bt_nus_init(&nus_cb);
	if (err) {
		LOG_ERR("Failed to initialize UART service (err: %d)", err);
		return;
	}

    return;
}
