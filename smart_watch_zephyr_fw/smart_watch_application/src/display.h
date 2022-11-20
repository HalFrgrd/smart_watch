#pragma once

#include <lvgl.h>

void display_init(void);

typedef struct
{
//   lv_obj_t *screen_gadgetbridge;
//   lv_obj_t *screen_gadgetbridge_body;

//   lv_obj_t *screen_notification;
//   lv_obj_t *screen_notification_source;
//   lv_obj_t *screen_notification_title;
//   lv_obj_t *screen_notification_body;

//   lv_obj_t *screen_call;
//   lv_obj_t *screen_call_name;
//   lv_obj_t *screen_call_number;
//   lv_obj_t *screen_call_cmd;


  lv_obj_t *screen_time;
  lv_obj_t *screen_time_hours_mins;
  lv_obj_t *screen_time_seconds;
  lv_obj_t *screen_time_date;
  lv_obj_t *screen_time_day_of_week;
  lv_obj_t *screen_time_divider_line;
  lv_obj_t *screen_time_last_sync;
  lv_obj_t *screen_time_ble_status;
  lv_obj_t *screen_time_batt_status;



//   lv_obj_t *btn;
//   lv_obj_t *screen_gif;


//   lv_obj_t *screen_analog_clock;
//   lv_obj_t *screen_analog_clock_meter;
//   lv_obj_t *screen_analog_clock_seconds;
//   lv_meter_indicator_t *screen_analog_clock_indic_min;
//   lv_meter_indicator_t *screen_analog_clock_indic_hour;


//   lv_obj_t *screen_music;
//   lv_obj_t *screen_music_song;
//   lv_obj_t *screen_music_artist;
//   bool screen_music_state_paused; // for animation
//   bool screen_music_state_toggle; // for commands

//   lv_obj_t *screen_music_state;
//   lv_obj_t *screen_music_bar;
//   int screen_music_position_val;
//   lv_obj_t *screen_music_position; // seconds into song
//   int screen_music_duration_val;
//   lv_obj_t *screen_music_duration; // length of song


//   lv_obj_t *screen_settings;
//   lv_obj_t *screen_settings_list;
//   lv_obj_t *screen_settings_silence;
//   lv_obj_t *screen_settings_silence_state_icon;
//   lv_obj_t *screen_settings_invert_colour;
//   lv_obj_t *screen_settings_bluetooth;
//   lv_obj_t *screen_settings_test_1;
//   lv_obj_t *screen_settings_test_2;



//   lv_obj_t *screen_ble_settings;
//   lv_obj_t *screen_ble_settings_list;
//   lv_obj_t *screen_ble_settings_toggle;
//   lv_obj_t *screen_ble_settings_advertise;

//   lv_obj_t *screen_steps;
//   lv_obj_t *screen_steps_counter;
//   lv_obj_t *screen_steps_status;
//   lv_obj_t *screen_steps_command;
//   lv_obj_t *screen_steps_sync;


//   lv_obj_t *screen_weather;
//   lv_obj_t *screen_weather_desc;
//   lv_obj_t *screen_weather_temp;
//   lv_obj_t *screen_weather_humidity;
//   lv_obj_t *screen_weather_wind;
//   lv_obj_t *screen_weather_loc;


//   lv_obj_t *screen_qr_code;


} lv_ui;

extern lv_ui ui;

// void interface_single_tap_cb();

// void interface_double_tap_cb();

// void interface_load_notif_screen();
// void interface_load_call_screen();

// void interface_button_1_cb(uint8_t pin_no, uint8_t button_action);
// void interface_button_2_cb(uint8_t pin_no, uint8_t button_action);
// void interface_button_3_cb(uint8_t pin_no, uint8_t button_action);
// void interface_button_4_cb(uint8_t pin_no, uint8_t button_action);

// void interface_notification_cb();

// void interface_update_datetime_strings();

// void music_song_position_cb(void *p_context);

// void interface_music_start_timer();

// void interface_music_stop_timer();
