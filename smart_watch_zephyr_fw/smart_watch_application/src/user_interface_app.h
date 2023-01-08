#pragma once

#include <lvgl.h>
#include <time.h>
#include "gadgetbridge.h"
#include "user_interface_state_machine.h"

void display_init(void);

typedef struct
{
    struct {
        lv_obj_t *screen;
        lv_obj_t *source;
        lv_obj_t *title;
        lv_obj_t *body;
    } screen_notification;

    struct {
        lv_obj_t *screen;
        lv_obj_t *name;
        lv_obj_t *number;
        lv_obj_t *cmd;
    } screen_call;

    struct {
        lv_obj_t *screen;
        lv_obj_t *hours_mins;
        lv_obj_t *seconds;
        lv_obj_t *date;
        lv_obj_t *day_of_week;
        lv_obj_t *divider_line;
        lv_obj_t *last_sync;
        lv_obj_t *ble_status;
        lv_obj_t *batt_status;
    } screen_time;

    struct {
        lv_obj_t *screen;
        lv_obj_t *meter;
        lv_obj_t *seconds;
        lv_meter_indicator_t *indic_min;
        lv_meter_indicator_t *indic_hour;
    } screen_analog_clock;

    struct {
        lv_obj_t *screen;
        lv_obj_t *song;
        lv_obj_t *artist;
        bool state_paused; // for animation
        bool state_toggle; // for commands

        lv_obj_t *state;
        lv_obj_t *bar;
        int position_val;
        lv_obj_t *position; // seconds into song
        int duration_val;
        lv_obj_t *duration; // length of song
        lv_obj_t *repeat_icon;
        lv_obj_t *shuffle_icon;
    } screen_music;

    struct {
        lv_obj_t *screen;
        lv_obj_t *list;
        lv_obj_t *silence;
        bool silenced_state;
        lv_obj_t *silence_state_icon;
        lv_obj_t *invert_colour;
        lv_obj_t *bluetooth;
        lv_obj_t *test_1;
        lv_obj_t *test_2;
        int focus_index;
    } screen_settings;

    struct {
        lv_obj_t *screen;
        lv_obj_t *list;
        lv_obj_t *toggle;
        lv_obj_t *advertise;
        int focus_index;
    } screen_ble_settings;

    struct {
        lv_obj_t *screen;
        lv_obj_t *counter;
        lv_obj_t *status;
        lv_obj_t *command;
        lv_obj_t *sync;
    } screen_steps;

    struct {
        lv_obj_t *screen;
        lv_obj_t *desc;
        lv_obj_t *temp;
        lv_obj_t *humidity;
        lv_obj_t *wind;
        lv_obj_t *loc;
    } screen_weather;

    struct {
        lv_obj_t *screen;
    } screen_qr_code;

    struct {
        lv_obj_t *screen;
        lv_obj_t *list;
        lv_obj_t *toggle;
        lv_obj_t *advertise;
    } screen_debug;
} lv_ui;

extern lv_ui ui;

void ui_button_0_callback(void);
void ui_button_1_callback(void);
void ui_button_2_callback(void);
void ui_button_3_callback(void);

// void interface_single_tap_cb();
// void interface_double_tap_cb();

void interface_update_datetime_strings(const time_t *rawtime);
void interface_update_battery_strings(const int batt_mV, unsigned int batt_pptt);
void interface_set_bluetooth_info(const char *new_ble_status);

void interface_notification_callback(const struct gb_message_t *gb_message);
void interface_weather_update_callback(const struct gb_message_t *gb_message);
void interface_musicinfo_update_callback(const struct gb_message_t *gb_message);
void interface_musicstate_update_callback(const struct gb_message_t *gb_message);

void music_song_position_cb();
