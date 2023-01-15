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
#include <bluetooth/services/ancs_client.h>

// #include <zephyr/mgmt/mcumgr/smp_bt.h>

#include "gadgetbridge.h"
#include "user_interface_app.h"
#include "bluetooth_ancs.h"

// #ifdef CONFIG_MCUMGR_CMD_FS_MGMT
// #include <zephyr/device.h>
// #include <zephyr/fs/fs.h>
// #include "fs_mgmt/fs_mgmt.h"
// #include <zephyr/fs/littlefs.h>
// #endif
// #ifdef CONFIG_MCUMGR_CMD_OS_MGMT
// #include "os_mgmt/os_mgmt.h"
// #endif
// #ifdef CONFIG_MCUMGR_CMD_IMG_MGMT
// #include "img_mgmt/img_mgmt.h"
// #endif
// #ifdef CONFIG_MCUMGR_CMD_STAT_MGMT
// #include "stat_mgmt/stat_mgmt.h"
// #endif
// #ifdef CONFIG_MCUMGR_CMD_SHELL_MGMT
// #include "shell_mgmt/shell_mgmt.h"
// #endif
// #ifdef CONFIG_MCUMGR_CMD_FS_MGMT
// #include "fs_mgmt/fs_mgmt.h"
// #endif

static struct bt_conn *current_conn;
#define DEVICE_NAME CONFIG_BT_DEVICE_NAME
#define DEVICE_NAME_LEN (sizeof(DEVICE_NAME) - 1)

static const struct bt_data advertising_data[] = {
	BT_DATA_BYTES(BT_DATA_FLAGS, (BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR)),
	BT_DATA_BYTES(BT_DATA_UUID16_ALL,
		      BT_UUID_16_ENCODE(BT_UUID_HRS_VAL),
		      BT_UUID_16_ENCODE(BT_UUID_BAS_VAL),
		      BT_UUID_16_ENCODE(BT_UUID_DIS_VAL)),
	BT_DATA(BT_DATA_NAME_COMPLETE, DEVICE_NAME, DEVICE_NAME_LEN),
	BT_DATA_BYTES(BT_DATA_UUID128_ALL, BT_UUID_NUS_VAL),
    BT_DATA_BYTES(BT_DATA_SOLICIT128, BT_UUID_ANCS_VAL),
	// BT_DATA_BYTES(BT_DATA_FLAGS, (BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR)),
    // BT_DATA(BT_DATA_NAME_SHORTENED, DEVICE_NAME, DEVICE_NAME_LEN),
};

// static const struct bt_data scan_response_data[] = {
// };

static struct bt_le_ext_adv *adv;


static int create_extended_advertising(void)
{
	int err;
	struct bt_le_adv_param param =
		BT_LE_ADV_PARAM_INIT(BT_LE_ADV_OPT_CONNECTABLE |
				     BT_LE_ADV_OPT_EXT_ADV,
				     BT_GAP_ADV_FAST_INT_MIN_2,
				     BT_GAP_ADV_FAST_INT_MAX_2,
				     NULL);

	err = bt_le_ext_adv_create(&param, NULL, &adv);
	if (err) {
		LOG_ERR("Failed to create advertiser set (err %d)\n", err);
		return err;
	}

	LOG_INF("Created adv");

	err = bt_le_ext_adv_set_data(adv, advertising_data, ARRAY_SIZE(advertising_data), NULL, 0);
	if (err) {
		LOG_ERR("Failed to set advertising data (err %d)\n", err);
		return err;
	}

	return 0;
}

static void start_extended_advertising(void)
{
	int err;

	err = bt_le_ext_adv_start(adv, NULL);
	if (err) {
		LOG_ERR("Failed to start advertising set (err %d)\n", err);
		return;
	}

	LOG_INF("Advertiser set started");
}


void bt_start_advertising(void){
	int err = create_extended_advertising();
    if (err) {
		LOG_ERR("Creating advertising failed (err %d)", err);
		return;
	}
    start_extended_advertising();
    
    // bt_le_adv_start(BT_LE_ADV_CONN, advertising_data, ARRAY_SIZE(advertising_data), scan_response_data, ARRAY_SIZE(scan_response_data));

    interface_set_bluetooth_info("ADV");
	LOG_INF("Advertising successfully started");
}

static void auth_cancel(struct bt_conn *conn)
{
	char addr[BT_ADDR_LE_STR_LEN];

	bt_addr_le_to_str(bt_conn_get_dst(conn), addr, sizeof(addr));

	LOG_INF("Pairing cancelled: %s", addr);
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
            struct gadgetbridge_message_work *gb_work = k_malloc(sizeof(struct gadgetbridge_message_work));
            gb_work->message_buffer_length = message_buffer_length;
            gb_work->message_buffer = (char*) k_malloc(message_buffer_length*sizeof(char));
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

#define MAX_MESSAGE_LENGTH_TO_APP 128

// Misc commands
void ble_send_command_info_msg(char *msg){
    static char data[MAX_MESSAGE_LENGTH_TO_APP] = {'\0'};
    snprintf(data, MAX_MESSAGE_LENGTH_TO_APP, "{t:\"info\", msg:\"%s\"}X\n", msg);
    send_command_data(data);
}

void ble_send_command_warn_msg(char * msg){
    static char data[MAX_MESSAGE_LENGTH_TO_APP]= {'\0'};
    snprintf(data, MAX_MESSAGE_LENGTH_TO_APP, "{t:\"warn\", msg:\"%s\"}X\n", msg);
    send_command_data(data);
}

void ble_send_command_error_msg(char * msg){
    static char data[MAX_MESSAGE_LENGTH_TO_APP]= {'\0'};
    snprintf(data, MAX_MESSAGE_LENGTH_TO_APP, "{t:\"error\", msg:\"%s\"}X\n", msg);
    send_command_data(data);
}

void ble_send_command_batt_status(int batt_percentage, float batt_voltage){
    static char data[MAX_MESSAGE_LENGTH_TO_APP] = {'\0'};
    snprintf(data, MAX_MESSAGE_LENGTH_TO_APP, "{t:\"status\", bat:%d, volt:%f}X\n", batt_percentage, batt_voltage);
    send_command_data(data);
}

void ble_send_command_find_phone(){
    static char data[] = "{t:\"findPhone\", n:true}X\n";
    send_command_data(data);
}


// Music Commands
void ble_send_command_music_play(){
    static char data[] = "{t:\"music\", n:\"play\"}X\n";
    send_command_data(data);
}
void ble_send_command_music_pause(){
    static char data[] = "{t:\"music\", n:\"pause\"}X\n";
    send_command_data(data);
}
void ble_send_command_music_next(){
    static char data[] = "{t:\"music\", n:\"next\"}X\n";
    send_command_data(data);
}
void ble_send_command_music_previous(){
    static char data[] = "{t:\"music\", n:\"previous\"}X\n";
    send_command_data(data);
}
void ble_send_command_volume_up(){
    static char data[] = "{t:\"music\", n:\"volumeup\"}X\n";
    send_command_data(data);
}
void ble_send_command_volume_down(){
    static char data[] = "{t:\"music\", n:\"volumedown\"}X\n";
    send_command_data(data);
}

// Call commands
void ble_send_command_call_accept(){
    static char data[] = "{t:\"call\", n:\"ACCEPT\"}X\n";
    send_command_data(data);
}
void ble_send_command_call_end(){
    static char data[] = "{t:\"call\", n:\"END\"}X\n";
    send_command_data(data);
}
void ble_send_command_call_incoming(){
    static char data[] = "{t:\"call\", n:\"INCOMING\"}X\n";
    send_command_data(data);
}
void ble_send_command_call_outgoing(){
    static char data[] = "{t:\"call\", n:\"OUTGOING\"}X\n";
    send_command_data(data);
}
void ble_send_command_call_reject(){
    static char data[] = "{t:\"call\", n:\"REJECT\"}X\n";
    send_command_data(data);
}
void ble_send_command_call_start(){
    static char data[] = "{t:\"call\", n:\"START\"}X\n";
    send_command_data(data);
}
void ble_send_command_call_ignore(){
    static char data[] = "{t:\"call\", n:\"IGNORE\"}X\n";
    send_command_data(data);
}

// Notify commands
void ble_send_command_notify_dismiss(int id){
    static char data[MAX_MESSAGE_LENGTH_TO_APP] = {'\0'};
    snprintf(data, MAX_MESSAGE_LENGTH_TO_APP, "{t:\"notify\", id:%d, n:\"DISMISS\"}", id);
    send_command_data(data);
}
void ble_send_command_notify_dismiss_all(){
    static char data[MAX_MESSAGE_LENGTH_TO_APP] = {'\0'};
    snprintf(data, MAX_MESSAGE_LENGTH_TO_APP, "{t:\"notify\", n:\"DISMISS_ALL\"}");
    send_command_data(data);
}
void ble_send_command_notify_open(int id){
    static char data[MAX_MESSAGE_LENGTH_TO_APP] = {'\0'};
    snprintf(data, MAX_MESSAGE_LENGTH_TO_APP, "{t:\"notify\", id:%d, n:\"OPEN\"}", id);
    send_command_data(data);
}
void ble_send_command_notify_mute(int id){
    static char data[MAX_MESSAGE_LENGTH_TO_APP] = {'\0'};
    snprintf(data, MAX_MESSAGE_LENGTH_TO_APP, "{t:\"notify\", id:%d, n:\"MUTE\"}", id);
    send_command_data(data);
}
void ble_send_command_notify_reply(int id, char *msg, char* tel){
    static char data[MAX_MESSAGE_LENGTH_TO_APP] = {'\0'};
    if (tel) {
        snprintf(data, MAX_MESSAGE_LENGTH_TO_APP, "{t:\"notify\", id:%d, n:\"REPLY\", tel:\"%s\", msg:\"%s\"}", id, tel, msg);
    }
    else {
        snprintf(data, MAX_MESSAGE_LENGTH_TO_APP, "{t:\"notify\", id:%d, n:\"REPLY\", msg:\"%s\"}", id, msg);
    }
    send_command_data(data);
}


// Firmware version
void ble_send_command_fw_versions(){
    static char data[MAX_MESSAGE_LENGTH_TO_APP];
    snprintf(data, MAX_MESSAGE_LENGTH_TO_APP, "{t:\"ver\", fw1:\"%d\", fw2:\"%d\"}", 1, 0);
    send_command_data(data);
}

// Activity data
void ble_send_command_activity_data(int hr){
    static char data[MAX_MESSAGE_LENGTH_TO_APP];

    int number_of_steps_since_last_sync = 12;

    if( number_of_steps_since_last_sync){
      snprintf(data, MAX_MESSAGE_LENGTH_TO_APP, "{t:\"act\", hrm:%d, stp:%d}X\n", hr, number_of_steps_since_last_sync);
      number_of_steps_since_last_sync = 0;
    }
    
    send_command_data(data);
}


static void MTU_exchange_cb(struct bt_conn *conn, uint8_t err, struct bt_gatt_exchange_params *params)
{
	if (!err) {
		LOG_INF("MTU exchange done. "); 
		LOG_INF("MTU length: %d", bt_gatt_get_mtu(current_conn)-3); //3 bytes ATT header
	} else {
		LOG_WRN("MTU exchange failed (err %" PRIu8 ")", err);
	}
}
static void request_mtu_exchange(void)
{	int err;
	static struct bt_gatt_exchange_params exchange_params;
	exchange_params.func = MTU_exchange_cb;

	err = bt_gatt_exchange_mtu(current_conn, &exchange_params);
	if (err) {
		LOG_WRN("MTU exchange failed (err %d)", err);
	} else {
		LOG_INF("MTU exchange pending");
	}
}

static void connected(struct bt_conn *conn, uint8_t err){
	if (err) {
		LOG_ERR("Connection failed (err 0x%02x)", err);
        interface_set_bluetooth_info("ERR");
	}
    LOG_INF("Connected");
    interface_set_bluetooth_info("CONN");

	current_conn= bt_conn_ref(conn);
	request_mtu_exchange();

    discover_gattp(conn);
}

static void disconnected(struct bt_conn *conn, uint8_t reason){
    char addr[BT_ADDR_LE_STR_LEN];

	bt_addr_le_to_str(bt_conn_get_dst(conn), addr, sizeof(addr));

    interface_set_bluetooth_info("DSCN");
	LOG_INF("Disconnected: %s (reason %u)", addr, reason);

    if (current_conn) {
		bt_conn_unref(current_conn);
		current_conn = NULL;
	}
}

BT_CONN_CB_DEFINE(conn_callbacks) = {
	.connected = connected,
	.disconnected = disconnected,
};


void bluetooth_init(void){
	int err;

    // os_mgmt_register_group();
    // img_mgmt_register_group();
    // stat_mgmt_register_group();

    // bluetooth_ancs_init();

	err = bt_enable(NULL);
	if (err) {
		LOG_ERR("Bluetooth init failed (err %d)", err);
		return;
	}
  	LOG_INF("Bluetooth initialized");

	bt_start_advertising();

	bt_conn_auth_cb_register(&auth_cb_display);

    // err = smp_bt_register();

    // if (err) {
    // printk("SMP BT register failed (err: %d)", err);
    // }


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
