#pragma once

void bluetooth_init(void);
void start_extended_advertising(void);

// Misc commands
void ble_send_command_info_msg(char *msg);
void ble_send_command_warn_msg(char * msg);
void ble_send_command_error_msg(char * msg);
void ble_send_command_batt_status(int batt_percentage, float batt_voltage);
void ble_send_command_find_phone();

// Music Commands
void ble_send_command_music_play();
void ble_send_command_music_pause();
void ble_send_command_music_next();
void ble_send_command_music_previous();
void ble_send_command_volume_up();
void ble_send_command_volume_down();

// Call commands
void ble_send_command_call_accept();
void ble_send_command_call_end();
void ble_send_command_call_incoming();
void ble_send_command_call_outgoing();
void ble_send_command_call_reject();
void ble_send_command_call_start();
void ble_send_command_call_ignore();


// Notify commands
void ble_send_command_notify_dismiss(int id);
void ble_send_command_notify_dismiss_all();
void ble_send_command_notify_open(int id);
void ble_send_command_notify_mute(int id);
void ble_send_command_notify_reply(int id, char *msg, char* tel);

// Firmware version
void ble_send_command_fw_versions();

// Activity data
void ble_send_command_activity_data(int hr);