#include <zephyr/zephyr.h>
#include <zephyr/kernel.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/logging/log.h>
LOG_MODULE_DECLARE(main_app_log);
#include <zephyr/drivers/display.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>

#include "user_interface_app.h"
#include "user_interface_state_machine.h"
#include "clock_timer.h"
#include "gadgetbridge.h"
#include "bluetooth_app.h"

#include <lvgl.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

// Fonts
// extern const lv_font_t ds_digital_italics;
extern const lv_font_t ds_digital_bold_italics;
// extern const lv_font_t ds_digital_bold_italics_60;
// extern const lv_font_t ds_digital_bold_italics_48;
extern const lv_font_t ds_digital_bold_italics_36;
extern const lv_font_t ds_digital_bold_italics_24;
// extern const lv_font_t ds_digital_bold_italics_18;
extern const lv_font_t ds_digital_bold_italics_12;
extern const lv_font_t pendule_ornamental_thin_digits;

// extern const lv_font_t tall_thin_digits_54;
extern const lv_font_t tall_thin_digits_48;
// extern const lv_font_t tall_thin_digits_38;
extern const lv_font_t tall_thin_digits_30;

lv_ui ui;

typedef enum {
    FPS_24HZ = 42,
    FPS_10HZ = 100,
    FPS_1HZ = 1000
} fps_wait_time_t;
static fps_wait_time_t fps_wait_time = FPS_1HZ;

static struct k_sem display_update_semaphore;

static void change_screen_state(ui_state_t new_state){
    // if(state_machine_is_state(S_MUSIC)) {
    //     // Go back to slower updates
    //     fps_wait_time = FPS_1HZ;
    // }
    
    if(new_state == S_TIME){
        state_machine_transition_to_state(S_TIME);
        lv_scr_load(ui.screen_time.screen);

    } else if(new_state == S_ANALOG_TIME){
        state_machine_transition_to_state(S_ANALOG_TIME);
        lv_scr_load(ui.screen_analog_clock.screen);

    } else if(new_state == S_MUSIC){
        // Go to fast refresh mode
        // fps_wait_time = FPS_10HZ;
        state_machine_transition_to_state(S_MUSIC);
        lv_scr_load(ui.screen_music.screen);

    } else if(new_state == S_WEATHER){
        state_machine_transition_to_state(S_WEATHER);
        lv_scr_load(ui.screen_weather.screen);

    } else if(new_state == S_SETTINGS){
        state_machine_transition_to_state(S_SETTINGS);
        lv_scr_load(ui.screen_settings.screen);

    } else if(new_state == S_BLE_SETTINGS){
        state_machine_transition_to_state(S_BLE_SETTINGS);
        lv_scr_load(ui.screen_ble_settings.screen);

    } else if(new_state == S_NOTIFICATION){
        state_machine_transition_to_state(S_NOTIFICATION);
        lv_scr_load(ui.screen_notification.screen);

    } else if(new_state == S_STEPS){
        state_machine_transition_to_state(S_STEPS);
        lv_scr_load(ui.screen_steps.screen);

    } else if(new_state == S_DEBUG){
        state_machine_transition_to_state(S_DEBUG);
        lv_scr_load(ui.screen_debug.screen);
    } else {
        LOG_ERR("State not recognised");
    }
    k_sem_give(&display_update_semaphore);
}

void interface_notification_callback(const struct gb_message_t *gb_message){
    const struct gb_notification_t gb = gb_message->data.gb_notification;
    lv_label_set_text(ui.screen_notification.source, gb.src ? gb.src : "unknown");
    lv_label_set_text(ui.screen_notification.title, gb.title ? gb.title : "unknown");
    lv_label_set_text(ui.screen_notification.body, gb.body ? gb.body : "unknown");
    change_screen_state(S_NOTIFICATION);
}



static void interface_init_screen_time(){
    // Create screen
    ui.screen_time.screen = lv_obj_create(NULL);
    lv_obj_set_scrollbar_mode(ui.screen_time.screen, LV_SCROLLBAR_MODE_OFF);

    // Line on screen
    static lv_point_t top_line_points[] = { {70, 48}, {128, 48} };
    lv_obj_t * top_line = lv_line_create(ui.screen_time.screen);
    lv_line_set_points(top_line, top_line_points, 2); 
    
    // Hours and mins
    ui.screen_time.hours_mins = lv_label_create(ui.screen_time.screen);
    lv_label_set_long_mode(ui.screen_time.hours_mins, LV_LABEL_LONG_WRAP );                     
    lv_label_set_text(ui.screen_time.hours_mins, "00:00");
    lv_obj_set_style_text_letter_space(ui.screen_time.hours_mins, 1,0);
    lv_obj_set_style_text_align(ui.screen_time.hours_mins, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_set_style_text_font(ui.screen_time.hours_mins, &tall_thin_digits_48, 0);
    lv_obj_align(ui.screen_time.hours_mins, LV_ALIGN_LEFT_MID, 2, 15);
      
    // Seconds
    ui.screen_time.seconds = lv_label_create(ui.screen_time.screen);
    lv_label_set_text(ui.screen_time.seconds, "00");
    lv_obj_set_style_text_letter_space(ui.screen_time.seconds, -1, 0);
    lv_obj_set_style_text_align(ui.screen_time.seconds, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_style_text_font(ui.screen_time.seconds, &tall_thin_digits_30, 0);
    lv_obj_align(ui.screen_time.seconds, LV_ALIGN_RIGHT_MID, -2, 23);
    
    // Main button style
    static lv_style_t button_style;
    lv_style_init(&button_style);
    lv_style_set_radius(&button_style, 3);
    lv_style_set_border_opa(&button_style, LV_OPA_COVER);
    lv_style_set_border_width(&button_style, 2);
    lv_style_set_border_color(&button_style, lv_color_black());
    lv_style_set_border_side(&button_style, LV_BORDER_SIDE_FULL);
    
    lv_obj_t * dof_button = lv_btn_create(ui.screen_time.screen);
    lv_obj_add_style(dof_button, &button_style, LV_PART_MAIN);
    lv_obj_align(dof_button, LV_ALIGN_TOP_LEFT, 3, 14);
    lv_obj_set_size(dof_button,  64, 36);


    // Day of the week
    ui.screen_time.day_of_week = lv_label_create(ui.screen_time.screen);
    lv_label_set_text(ui.screen_time.day_of_week, "TUE");
    lv_obj_align(ui.screen_time.day_of_week, LV_ALIGN_TOP_LEFT, 6, 15);
    lv_obj_set_style_text_align(ui.screen_time.day_of_week, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_set_style_text_font(ui.screen_time.day_of_week, &ds_digital_bold_italics_36, 0);

    ui.screen_time.date = lv_label_create(ui.screen_time.screen);
    //lv_label_set_text(ui.screen_time.date, "TUE");
    lv_obj_set_style_text_align(ui.screen_time.date, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_align(ui.screen_time.date, LV_ALIGN_BOTTOM_LEFT, 4, -2);
    lv_obj_set_style_text_font(ui.screen_time.date, &ds_digital_bold_italics_24, 0);


    static lv_point_t bot_line_points[] = { {0, 100}, {128, 100} };
    ui.screen_time.divider_line = lv_line_create(ui.screen_time.screen);
    lv_line_set_points(ui.screen_time.divider_line, bot_line_points, 2); 

    
    int offset = -36;

    // Sync status
    ui.screen_time.last_sync = lv_label_create(ui.screen_time.screen);
    lv_label_set_text(ui.screen_time.last_sync, "X");
    lv_obj_set_style_text_align(ui.screen_time.last_sync, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_style_text_font(ui.screen_time.last_sync, &ds_digital_bold_italics_12,0);
    lv_obj_align(ui.screen_time.last_sync, LV_ALIGN_TOP_RIGHT, -2, 14);

    lv_obj_t * last_sync_test = lv_label_create(ui.screen_time.screen);
    lv_label_set_text(last_sync_test, "SNC");
    lv_obj_set_style_text_align(last_sync_test, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_set_style_text_font(last_sync_test, &ds_digital_bold_italics_12,0);
    lv_obj_align(last_sync_test, LV_ALIGN_TOP_RIGHT,offset,14);
    

    // BLE status
    ui.screen_time.ble_status = lv_label_create(ui.screen_time.screen);
    lv_label_set_text(ui.screen_time.ble_status, "X");
    lv_obj_set_style_text_align(ui.screen_time.ble_status, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_style_text_font(ui.screen_time.ble_status, &ds_digital_bold_italics_12,0);
    lv_obj_align(ui.screen_time.ble_status, LV_ALIGN_TOP_RIGHT, -2, 24);

    lv_obj_t * status_text = lv_label_create(ui.screen_time.screen);
    lv_label_set_text(status_text, "BLE");
    lv_obj_set_style_text_align(status_text, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_set_style_text_font(status_text, &ds_digital_bold_italics_12,0);
    lv_obj_align(status_text, LV_ALIGN_TOP_RIGHT, offset, 24);
    
    // Batt status
    ui.screen_time.batt_status = lv_label_create(ui.screen_time.screen);
    lv_label_set_text(ui.screen_time.batt_status, "X");
    lv_obj_set_style_text_align(ui.screen_time.batt_status, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_style_text_font(ui.screen_time.batt_status, &ds_digital_bold_italics_12,0);
    lv_obj_align(ui.screen_time.batt_status, LV_ALIGN_TOP_RIGHT,-2, 36);

    lv_obj_t * batt_status_text = lv_label_create(ui.screen_time.screen);
    lv_label_set_text(batt_status_text, "BAT");
    lv_obj_set_style_text_align(batt_status_text, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_set_style_text_font(batt_status_text, &ds_digital_bold_italics_12,0);
    lv_obj_align(batt_status_text, LV_ALIGN_TOP_RIGHT,offset,36 );

}


void interface_update_datetime_strings(const time_t *rawtime){
    struct tm *local_time = gmtime(rawtime);

    lv_label_set_text_fmt(ui.screen_time.hours_mins,  "%02d:%02d", local_time->tm_hour, local_time->tm_min);
    lv_label_set_text_fmt(ui.screen_time.seconds, "%02d", local_time->tm_sec);
    static const char day_of_week_lookup[][3+1] = {
        "SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"
    };
    lv_label_set_text_fmt(ui.screen_time.date, "%d:%02d:%02d:%03d", local_time->tm_year %100, local_time->tm_mon + 1, local_time->tm_mday, local_time->tm_yday);
    lv_label_set_text(ui.screen_time.day_of_week, day_of_week_lookup[local_time->tm_wday]);

    lv_meter_set_indicator_end_value(ui.screen_analog_clock.meter, ui.screen_analog_clock.indic_min, local_time->tm_min);
    lv_meter_set_indicator_end_value(ui.screen_analog_clock.meter, ui.screen_analog_clock.indic_hour, ((((int)local_time->tm_hour) -1) % 12) +1);
    lv_label_set_text_fmt(ui.screen_analog_clock.seconds, "%02d", local_time->tm_sec);

    time_t last_sync = clock_timer_time_since_last_sync();
    lv_label_set_text_fmt(ui.screen_time.last_sync, "%dm", ( (int ) last_sync) / 60);

    // Update music:
    music_song_position_cb();
}

void interface_update_battery_strings(const int batt_mV, unsigned int batt_pptt){
    lv_label_set_text_fmt(ui.screen_time.batt_status, "%dmV", batt_mV);
}

static void interface_init_screen_notification(){

    // Create the screen
    ui.screen_notification.screen = lv_obj_create(NULL);
    lv_obj_set_scrollbar_mode(ui.screen_notification.screen, LV_SCROLLBAR_MODE_OFF);

    // Source text
    ui.screen_notification.source = lv_label_create(ui.screen_notification.screen);
    lv_label_set_long_mode(ui.screen_notification.source, LV_LABEL_LONG_SCROLL_CIRCULAR );   
    lv_label_set_text(ui.screen_notification.source, "WhatsApp");
    lv_obj_set_size(ui.screen_notification.source, 128, 20 ); 
    lv_obj_set_style_text_align(ui.screen_notification.source, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_align(ui.screen_notification.source, LV_ALIGN_TOP_MID, 0, 10);
    
    static lv_style_t screen_notification_source_style;
    lv_style_init(&screen_notification_source_style);
    lv_style_set_text_font(&screen_notification_source_style, &lv_font_montserrat_14);
    lv_obj_add_style(ui.screen_notification.source, &screen_notification_source_style, LV_PART_MAIN);

    static lv_point_t line_points[] = { {0, 0}, {128, 0} };
    static lv_style_t style_line;
    lv_style_init(&style_line);
    lv_style_set_line_width(&style_line, 1);
    lv_style_set_line_color(&style_line, lv_color_black());
    lv_style_set_line_rounded(&style_line, false);

    static lv_obj_t * source_line;
    source_line = lv_line_create(ui.screen_notification.source);
    lv_line_set_points(source_line, line_points, 2); 
    lv_obj_add_style(source_line, &style_line, 0);
    lv_obj_align(source_line, LV_ALIGN_BOTTOM_MID,0,-2);


    // Title text
    ui.screen_notification.title = lv_label_create(ui.screen_notification.screen);
    lv_label_set_long_mode(ui.screen_notification.title, LV_LABEL_LONG_SCROLL_CIRCULAR );   
    lv_label_set_text(ui.screen_notification.title, "Important group chat");
    lv_obj_set_size(ui.screen_notification.title, 128, 20 ); 
    lv_obj_set_style_text_align(ui.screen_notification.title, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_align(ui.screen_notification.title, LV_ALIGN_TOP_MID, 0, 32);
    
    static lv_style_t screen_notification_title_style;
    lv_style_init(&screen_notification_title_style);
    lv_style_set_text_font(&screen_notification_title_style, &lv_font_montserrat_14);
    lv_obj_add_style(ui.screen_notification.title, &screen_notification_title_style, LV_PART_MAIN);

    //static lv_point_t line_points[] = { {0, 0}, {128, 0} };
    //static lv_style_t style_line;
    //lv_style_init(&style_line);
    //lv_style_set_line_width(&style_line, 1);
    //lv_style_set_line_color(&style_line, lv_color_black());
    //lv_style_set_line_rounded(&style_line, false);

    static lv_obj_t * title_line;
    title_line = lv_line_create(ui.screen_notification.title);
    lv_line_set_points(title_line, line_points, 2); 
    lv_obj_add_style(title_line, &style_line, 0);
    lv_obj_align(title_line, LV_ALIGN_BOTTOM_MID,0,-2);

    // Body text
    ui.screen_notification.body = lv_label_create(ui.screen_notification.screen);
    lv_label_set_long_mode(ui.screen_notification.body, LV_LABEL_LONG_WRAP );   
    lv_label_set_text(ui.screen_notification.body, "Lorem Ipsum is simply dummy text of the printing and typesetting industry. Lorem Ipsum has been the industry's standard dummy text ever since the 1500s, when an unknown printer took a galley of type and scrambled it to make a type specimen book.  ");
    lv_obj_set_width(ui.screen_notification.body, 128 ); 
    lv_obj_set_height(ui.screen_notification.body, 80 ); 

    lv_obj_set_style_text_align(ui.screen_notification.body, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_align(ui.screen_notification.body, LV_ALIGN_BOTTOM_MID, 0, 10);
    
    static lv_style_t screen_notification_body_style;
    lv_style_init(&screen_notification_body_style);
    lv_style_set_text_font(&screen_notification_body_style, &lv_font_montserrat_14);
    lv_obj_add_style(ui.screen_notification.body, &screen_notification_body_style, LV_PART_MAIN);

    lv_obj_add_flag(ui.screen_notification.body, LV_OBJ_FLAG_SCROLLABLE );

}


static void interface_init_screen_call(){
    // Create the screen
    ui.screen_call.screen = lv_obj_create(NULL);

    lv_obj_t * call_icon = lv_label_create(ui.screen_call.screen);
    lv_label_set_text(call_icon, LV_SYMBOL_CALL);
    lv_obj_align(call_icon, LV_ALIGN_TOP_LEFT, 0, 5);
    
    static lv_style_t screen_call_icon;
    lv_style_init(&screen_call_icon);
    lv_style_set_text_font(&screen_call_icon, &lv_font_montserrat_40);
    lv_obj_add_style(call_icon, &screen_call_icon, LV_PART_MAIN);
    
    // Name text
    ui.screen_call.name = lv_label_create(ui.screen_call.screen);
    lv_label_set_long_mode(ui.screen_call.name, LV_LABEL_LONG_CLIP   );   
    lv_label_set_text(ui.screen_call.name, "Caller name");
    lv_obj_set_width(ui.screen_call.name, 128); 
    lv_obj_set_style_text_align(ui.screen_call.name, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(ui.screen_call.name, LV_ALIGN_CENTER, 0, 0);
    
    static lv_style_t screen_call_name_style;
    lv_style_init(&screen_call_name_style);
    lv_style_set_text_font(&screen_call_name_style, &lv_font_montserrat_22);
    lv_obj_add_style(ui.screen_call.name, &screen_call_name_style, LV_PART_MAIN);

    // Number text
    ui.screen_call.number = lv_label_create(ui.screen_call.screen);
    lv_label_set_long_mode(ui.screen_call.number, LV_LABEL_LONG_CLIP   );   
    lv_label_set_text(ui.screen_call.number, "+1234567890");
    lv_obj_set_width(ui.screen_call.number, 128); 
    lv_obj_set_style_text_align(ui.screen_call.number, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(ui.screen_call.number, LV_ALIGN_CENTER, 0, 32);
    
    static lv_style_t screen_call_number_style;
    lv_style_init(&screen_call_number_style);
    lv_style_set_text_font(&screen_call_number_style, &lv_font_montserrat_22);
    lv_obj_add_style(ui.screen_call.number, &screen_call_number_style, LV_PART_MAIN);

    // Cmd text
    ui.screen_call.cmd = lv_label_create(ui.screen_call.screen);
    lv_label_set_long_mode(ui.screen_call.cmd, LV_LABEL_LONG_DOT  );   
    lv_label_set_text(ui.screen_call.cmd, "Incoming");
    lv_obj_set_width(ui.screen_call.cmd, 80); 
    lv_obj_set_style_text_align(ui.screen_call.cmd, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(ui.screen_call.cmd, LV_ALIGN_TOP_RIGHT, 0, 16);
    
    static lv_style_t screen_call_cmd_style;
    lv_style_init(&screen_call_cmd_style);
    lv_style_set_text_font(&screen_call_cmd_style, &lv_font_montserrat_22);
    lv_obj_add_style(ui.screen_call.cmd, &screen_call_cmd_style, LV_PART_MAIN);
  
}

void interface_set_bluetooth_info(const char *new_ble_status){
    if (ui.screen_time.ble_status){
        lv_label_set_text(ui.screen_time.ble_status, new_ble_status);
    } else {
        LOG_DBG("Couldn't set ble status");
    }
}

//#include "lv_lib_gif/lv_gif.h"



//static void interface_init_screen_gif_screen(lv_ui *ui){
//  ui.screen_gif = lv_obj_create(NULL);

//  extern const uint8_t example_gif_map[]; 
//  static lv_obj_t * gif;
//  gif = lv_gif_create_from_data(ui.screen_gif, example_gif_map);


//  lv_obj_set_size(gif, 64, 64 ); 
//  lv_obj_align(gif, LV_ALIGN_CENTER, 0, 0);


//  lv_obj_t * img = lv_img_create(ui.screen_gif);

//  extern const lv_img_dsc_t test_small;

//  /*From variable*/
//  lv_img_set_src(img, &test_small);


//}


// static void set_value_analog_meter(void * indic, int32_t v)
// {
//     lv_meter_set_indicator_end_value(ui.screen_analog_clock.meter, indic, v);
// }

static void interface_init_screen_analog_clock(){
  
    ui.screen_analog_clock.screen = lv_obj_create(NULL);
    lv_obj_set_scrollbar_mode(ui.screen_analog_clock.screen, LV_SCROLLBAR_MODE_OFF);

    ui.screen_analog_clock.meter = lv_meter_create(ui.screen_analog_clock.screen);
    lv_obj_set_size(ui.screen_analog_clock.meter, 140,140); 
    lv_obj_align(ui.screen_analog_clock.meter, LV_ALIGN_CENTER, 0, 2);


    /*Create a scale for the minutes*/
    /*61 ticks in a 360 degrees range (the last and the first line overlaps)*/
    lv_meter_scale_t * scale_min = lv_meter_add_scale(ui.screen_analog_clock.meter);
    lv_meter_set_scale_ticks(ui.screen_analog_clock.meter, scale_min, 61, 1, 10, lv_color_black());
    lv_meter_set_scale_range(ui.screen_analog_clock.meter, scale_min, 0, 60, 360, 270);

    /*Create an other scale for the hours. It's only visual and contains only major ticks*/
    lv_meter_scale_t * scale_hour = lv_meter_add_scale(ui.screen_analog_clock.meter);
    lv_meter_set_scale_ticks(ui.screen_analog_clock.meter, scale_hour, 12, 0, 0, lv_color_black());               /*12 ticks*/
    lv_meter_set_scale_major_ticks(ui.screen_analog_clock.meter, scale_hour, 1, 2, 10, lv_color_black(), 10);    /*Every tick is major*/
    lv_meter_set_scale_range(ui.screen_analog_clock.meter, scale_hour, 1, 12, 330, 300);       /*[1..12] values in an almost full circle*/

    ui.screen_analog_clock.indic_min = lv_meter_add_needle_line(ui.screen_analog_clock.meter, scale_min, 2, lv_color_black(), 0);

    ui.screen_analog_clock.indic_hour = lv_meter_add_needle_line(ui.screen_analog_clock.meter, scale_hour, 3, lv_color_black(), -30);
    
    //lv_meter_set_indicator_end_value(ui.screen_analog_clock.meter, ui.screen_analog_clock.indic_hour, 6);


    ui.screen_analog_clock.seconds = lv_label_create(ui.screen_analog_clock.screen);
    lv_label_set_text(ui.screen_analog_clock.seconds, "31");
    lv_obj_set_size(ui.screen_analog_clock.seconds, 30, 30 ); 
    lv_obj_set_style_text_align(ui.screen_analog_clock.seconds, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(ui.screen_analog_clock.seconds, LV_ALIGN_BOTTOM_RIGHT, -5, 15);
    

}



void music_song_position_cb()
{
    if(!ui.screen_music.state_paused){ //if the song is playing
    
      ui.screen_music.position_val += 1;

      lv_label_set_text_fmt(ui.screen_music.position, "%d:%02d",ui.screen_music.position_val/60,ui.screen_music.position_val%60);

      if(ui.screen_music.duration_val){
        int percentage_complete = 100*ui.screen_music.position_val/ui.screen_music.duration_val;
        percentage_complete = (int) CLAMP(percentage_complete, 0, 100);
        lv_bar_set_value(ui.screen_music.bar, percentage_complete, LV_ANIM_OFF);

        int x2 = ((lv_bar_t *)ui.screen_music.bar)->indic_area.x2;
        lv_obj_set_x(ui.screen_music.position, MAX(x2-12,0));
      }
    }
  
}

// APP_TIMER_DEF(screen_music_position_timer); 

// void interface_music_start_timer(){
//    ret_code_t err_code = app_timer_start(screen_music_position_timer, APP_TIMER_TICKS(1000), NULL);
//     APP_ERROR_CHECK(err_code);
// }

// void interface_music_stop_timer(){
//    ret_code_t err_code = app_timer_stop(screen_music_position_timer);
//     APP_ERROR_CHECK(err_code);
// }

static void interface_init_screen_music(){
    // Create the screen
    ui.screen_music.screen = lv_obj_create(NULL);

    // Song text
    ui.screen_music.song = lv_label_create(ui.screen_music.screen);
    lv_label_set_long_mode(ui.screen_music.song, LV_LABEL_LONG_SCROLL_CIRCULAR );   
    lv_label_set_text(ui.screen_music.song, "Unknown");
    lv_obj_set_width(ui.screen_music.song, 128); 
    lv_obj_set_style_text_align(ui.screen_music.song, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(ui.screen_music.song, LV_ALIGN_TOP_MID, 0, 20);
    
    static lv_style_t screen_music_song_style;
    lv_style_init(&screen_music_song_style);
    lv_style_set_text_font(&screen_music_song_style, &lv_font_montserrat_28);
    lv_obj_add_style(ui.screen_music.song, &screen_music_song_style, LV_PART_MAIN);
    
    // Artist text
    ui.screen_music.artist = lv_label_create(ui.screen_music.screen);
    lv_label_set_long_mode(ui.screen_music.artist, LV_LABEL_LONG_SCROLL_CIRCULAR );   
    lv_label_set_text(ui.screen_music.artist, "Unknown");
    lv_obj_set_width(ui.screen_music.artist, 128); 
    lv_obj_set_style_text_align(ui.screen_music.artist, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(ui.screen_music.artist, LV_ALIGN_CENTER, 0, 0);
    
    static lv_style_t screen_music_artist_style;
    lv_style_init(&screen_music_artist_style);
    lv_style_set_text_font(&screen_music_artist_style, &lv_font_montserrat_14);
    lv_obj_add_style(ui.screen_music.artist, &screen_music_artist_style, LV_PART_MAIN);

    // State text
    ui.screen_music.state = lv_label_create(ui.screen_music.screen);
    lv_label_set_long_mode(ui.screen_music.state, LV_LABEL_LONG_SCROLL_CIRCULAR );   
    lv_label_set_text(ui.screen_music.state, LV_SYMBOL_PLAY);
    lv_obj_set_width(ui.screen_music.state, 64); 
    lv_obj_set_style_text_align(ui.screen_music.state, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_align(ui.screen_music.state, LV_ALIGN_LEFT_MID, 19, 25);
    
    static lv_style_t screen_music_state_style;
    lv_style_init(&screen_music_state_style);
    lv_style_set_text_font(&screen_music_state_style, &lv_font_montserrat_14);
    lv_obj_add_style(ui.screen_music.state, &screen_music_state_style, LV_PART_MAIN);

    ui.screen_music.state_paused = true;
    ui.screen_music.state_toggle = true;

    // Repeat icon
    ui.screen_music.repeat_icon = lv_label_create(ui.screen_music.screen);
    lv_label_set_long_mode(ui.screen_music.repeat_icon, LV_LABEL_LONG_SCROLL_CIRCULAR );   
    lv_label_set_text(ui.screen_music.repeat_icon, LV_SYMBOL_LOOP);
    lv_obj_set_width(ui.screen_music.repeat_icon, 64); 
    lv_obj_set_style_text_align(ui.screen_music.repeat_icon, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_align(ui.screen_music.repeat_icon, LV_ALIGN_CENTER, 0, 25);
    
    static lv_style_t screen_music_repeat_icon_style;
    lv_style_init(&screen_music_repeat_icon_style);
    lv_style_set_text_font(&screen_music_repeat_icon_style, &lv_font_montserrat_14);
    lv_obj_add_style(ui.screen_music.repeat_icon, &screen_music_repeat_icon_style, LV_PART_MAIN);

    // Shuffle icon
    ui.screen_music.shuffle_icon = lv_label_create(ui.screen_music.screen);
    lv_label_set_long_mode(ui.screen_music.shuffle_icon, LV_LABEL_LONG_SCROLL_CIRCULAR );   
    lv_label_set_text(ui.screen_music.shuffle_icon, LV_SYMBOL_LOOP);
    lv_obj_set_width(ui.screen_music.shuffle_icon, 64); 
    lv_obj_set_style_text_align(ui.screen_music.shuffle_icon, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_align(ui.screen_music.shuffle_icon, LV_ALIGN_RIGHT_MID, -10, 25);
    
    static lv_style_t screen_music_shuffle_icon_style;
    lv_style_init(&screen_music_shuffle_icon_style);
    lv_style_set_text_font(&screen_music_shuffle_icon_style, &lv_font_montserrat_14);
    lv_obj_add_style(ui.screen_music.shuffle_icon, &screen_music_shuffle_icon_style, LV_PART_MAIN);

    // Bar
    static lv_style_t style_bg;
    static lv_style_t style_indic;

    lv_style_init(&style_bg);
    lv_style_set_border_color(&style_bg, lv_color_black());
    lv_style_set_border_width(&style_bg, 2);
    //lv_style_set_pad_all(&style_bg, 6); /*To make the indicator smaller*/
    //lv_style_set_radius(&style_bg, 6);

    //lv_style_set_anim_time(&style_bg, 1000);

    lv_style_init(&style_indic);
    //lv_style_set_bg_opa(&style_indic, LV_OPA_COVER);
    lv_style_set_bg_color(&style_indic, lv_color_black());
    lv_style_set_radius(&style_indic, 3);

    ui.screen_music.bar = lv_bar_create(ui.screen_music.screen);
    //lv_obj_remove_style_all(ui.screen_music.bar);  /*To have a clean start*/
    lv_obj_add_style(ui.screen_music.bar, &style_bg, LV_PART_MAIN );
    lv_obj_add_style(ui.screen_music.bar, &style_indic, LV_PART_INDICATOR);

    lv_obj_set_size(ui.screen_music.bar, 90, 10);
    lv_obj_align(ui.screen_music.bar, LV_ALIGN_BOTTOM_MID, 0, -20);
    lv_bar_set_value(ui.screen_music.bar, 0, LV_ANIM_OFF);

    //lv_obj_set_size(bar, 200, 20);
    //lv_obj_center(bar);
    //lv_bar_set_value(bar, 100, LV_ANIM_ON);

    
    // Position text
    ui.screen_music.position = lv_label_create(ui.screen_music.screen);
    lv_label_set_long_mode(ui.screen_music.position, LV_LABEL_LONG_SCROLL_CIRCULAR );   
    lv_label_set_text(ui.screen_music.position, "0:00");
    //lv_obj_set_width(ui.screen_music.position, 40); 
    lv_obj_set_style_text_align(ui.screen_music.position, LV_ALIGN_BOTTOM_MID, 0);
    lv_obj_set_y(ui.screen_music.position,108);
    
    static lv_style_t screen_music_position_style;
    lv_style_init(&screen_music_position_style);
    lv_style_set_text_font(&screen_music_position_style, &lv_font_montserrat_14);
    lv_obj_add_style(ui.screen_music.position, &screen_music_position_style, LV_PART_MAIN);
    
    ui.screen_music.position_val = 0;
    //lv_timer_t * screen_music_position_timer = lv_timer_create(music_song_position_cb, 1000, NULL);

    // ret_code_t err_code = app_timer_create(&screen_music_position_timer,
    //                             APP_TIMER_MODE_REPEATED,
    //                             music_song_position_cb);
    // APP_ERROR_CHECK(err_code);


    // Duration text
    ui.screen_music.duration = lv_label_create(ui.screen_music.screen);
    lv_label_set_long_mode(ui.screen_music.duration, LV_LABEL_LONG_SCROLL_CIRCULAR );   
    lv_label_set_text(ui.screen_music.duration, "");
    lv_obj_set_width(ui.screen_music.duration, 50); 
    lv_obj_set_style_text_align(ui.screen_music.duration, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(ui.screen_music.duration, LV_ALIGN_RIGHT_MID, -19, 25);
    
    static lv_style_t screen_music_duration_style;
    lv_style_init(&screen_music_duration_style);
    lv_style_set_text_font(&screen_music_duration_style, &lv_font_montserrat_14);
    lv_obj_add_style(ui.screen_music.duration, &screen_music_duration_style, LV_PART_MAIN);
    
    ui.screen_music.position_val = 0;
}

void interface_musicinfo_update_callback(const struct gb_message_t *gb_message){
    struct gb_musicinfo_t gb = gb_message->data.gb_musicinfo;
    const char *artist_name = gb.artist;
    const char *song_name = gb.track;

    lv_label_set_text(ui.screen_music.artist, strlen(artist_name) > 0 ? artist_name : "unknown");
    lv_label_set_text(ui.screen_music.song, strlen(song_name) > 0 ? song_name : "unknown");

    ui.screen_music.duration_val = gb.dur;
    lv_label_set_text_fmt(ui.screen_music.duration, "%d:%02d", ui.screen_music.duration_val / 60, ui.screen_music.duration_val % 60);
    // change_screen_state(S_MUSIC);
}

void interface_musicstate_update_callback(const struct gb_message_t *gb_message){
    struct gb_musicstate_t gb = gb_message->data.gb_musicstate;
    ui.screen_music.position_val = gb.position;

    music_song_position_cb();

    ui.screen_music.state_paused = strncmp(gb.state, "pause", 5) ? false : true;
    
    if (ui.screen_music.state_paused) {
        lv_label_set_text(ui.screen_music.state, LV_SYMBOL_PLAY);
        // interface_music_stop_timer();
    }
    else{
        lv_label_set_text(ui.screen_music.state, LV_SYMBOL_PAUSE);
        // interface_music_start_timer();
    }

    if(gb.repeat){
        lv_label_set_text(ui.screen_music.repeat_icon, LV_SYMBOL_LOOP);
    } else{
        lv_label_set_text(ui.screen_music.repeat_icon, "");
    }

    if(gb.shuffle){
        lv_label_set_text(ui.screen_music.shuffle_icon, LV_SYMBOL_SHUFFLE);
    } else{
        lv_label_set_text(ui.screen_music.shuffle_icon, "");
    }

    // change_screen_state(S_MUSIC);
}

static void screen_settings_list_event_handler(lv_event_t * e){
    lv_event_code_t code = lv_event_get_code(e);
    lv_obj_t * obj = lv_event_get_target(e);
    if(code == LV_EVENT_CLICKED) {
        LOG_INF("Settings event handler clicked: %s", lv_list_get_btn_text(ui.screen_settings.list, obj));
    }

    if(obj == ui.screen_settings.silence){
        if(ui.screen_settings.silenced_state){
            ui.screen_settings.silenced_state = false;
            lv_label_set_text(ui.screen_settings.silence_state_icon, LV_SYMBOL_VOLUME_MAX);
        }else{
            ui.screen_settings.silenced_state = true;
            lv_label_set_text(ui.screen_settings.silence_state_icon, LV_SYMBOL_MUTE);
        }
    } else if(obj == ui.screen_settings.bluetooth){
      change_screen_state(S_BLE_SETTINGS);
    }
    // lv_task_handler();
}

static void interface_init_screen_settings(){
    // Create the screen
    ui.screen_settings.screen = lv_obj_create(NULL);
    lv_obj_set_scrollbar_mode(ui.screen_settings.screen, LV_SCROLLBAR_MODE_OFF);

    /*Create a list*/
    ui.screen_settings.list = lv_list_create(ui.screen_settings.screen);
    lv_obj_set_size(ui.screen_settings.list, 150, 128);
    lv_obj_align(ui.screen_settings.list, LV_ALIGN_CENTER, 0, 5);

    lv_list_add_text(ui.screen_settings.list, LV_SYMBOL_SETTINGS " Settings");
   
    // Main button style
    static lv_style_t button_style;
    lv_style_init(&button_style);
    lv_style_set_radius(&button_style, 3);
    lv_style_set_border_opa(&button_style, LV_OPA_COVER);
    lv_style_set_border_width(&button_style, 2);
    lv_style_set_border_color(&button_style, lv_color_black());
    lv_style_set_border_side(&button_style, LV_BORDER_SIDE_FULL);
    
    // Focused button style
    static lv_style_t button_style_focused;
    lv_style_init(&button_style_focused);
    lv_style_set_text_color(&button_style_focused, lv_color_white());
    lv_style_set_bg_color(&button_style_focused, lv_color_black());

    // List buttons
    ui.screen_settings.silenced_state = false;
    ui.screen_settings.silence = lv_list_add_btn(ui.screen_settings.list, NULL, "Silence" );
    lv_obj_add_style(ui.screen_settings.silence, &button_style, LV_PART_MAIN);
    lv_obj_add_event_cb(ui.screen_settings.silence, screen_settings_list_event_handler, LV_EVENT_CLICKED, NULL);
    lv_obj_add_style(ui.screen_settings.silence, &button_style_focused, LV_STATE_FOCUSED);
    ui.screen_settings.silence_state_icon = lv_label_create(ui.screen_settings.silence);
    lv_label_set_text(ui.screen_settings.silence_state_icon, LV_SYMBOL_VOLUME_MAX);

    ui.screen_settings.invert_colour = lv_list_add_btn(ui.screen_settings.list, NULL, "Inverted");
    lv_obj_add_style(ui.screen_settings.invert_colour, &button_style, LV_PART_MAIN);
    lv_obj_add_event_cb(ui.screen_settings.invert_colour, screen_settings_list_event_handler, LV_EVENT_CLICKED, NULL);
    lv_obj_add_style(ui.screen_settings.invert_colour, &button_style_focused, LV_STATE_FOCUSED);
    //lv_obj_add_state(ui.screen_settings.invert_colour, LV_STATE_FOCUSED);
    
    ui.screen_settings.bluetooth = lv_list_add_btn(ui.screen_settings.list, NULL, "Bluetooth");
    lv_obj_add_style(ui.screen_settings.bluetooth, &button_style, LV_PART_MAIN);
    lv_obj_add_event_cb(ui.screen_settings.bluetooth, screen_settings_list_event_handler, LV_EVENT_CLICKED, NULL);
    lv_obj_add_style(ui.screen_settings.bluetooth, &button_style_focused, LV_STATE_FOCUSED);

    ui.screen_settings.test_1 = lv_list_add_btn(ui.screen_settings.list, NULL, "Test 1");
    lv_obj_add_style(ui.screen_settings.test_1, &button_style, LV_PART_MAIN);
    lv_obj_add_event_cb(ui.screen_settings.test_1, screen_settings_list_event_handler, LV_EVENT_CLICKED, NULL);
    lv_obj_add_style(ui.screen_settings.test_1, &button_style_focused, LV_STATE_FOCUSED);

    ui.screen_settings.test_2 = lv_list_add_btn(ui.screen_settings.list, NULL, "Test 2");
    lv_obj_add_style(ui.screen_settings.test_2, &button_style, LV_PART_MAIN);
    lv_obj_add_event_cb(ui.screen_settings.test_2, screen_settings_list_event_handler, LV_EVENT_CLICKED, NULL);
    lv_obj_add_style(ui.screen_settings.test_2, &button_style_focused, LV_STATE_FOCUSED);
}


static void screen_ble_settings_list_event_handler(lv_event_t * e)
{
    lv_event_code_t code = lv_event_get_code(e);
    lv_obj_t * obj = lv_event_get_target(e);
    if(code == LV_EVENT_CLICKED) {
        LOG_INF("BLE settings list callback clicked: %s", lv_list_get_btn_text(ui.screen_ble_settings.list, obj));
    }

    //if(obj == ui.screen_ble_settings.toggle){
        //if(ble_enabled){
        //  ble_enabled = false;
          
        //} else{
        //  ble_enabled = true;
        //}
    //}

    if(obj == ui.screen_ble_settings.advertise){
        LOG_DBG("Clicked BLE advertise");
        bt_start_advertising();
    }

}


static void interface_init_screen_ble_settings(){
    // Create the screen
    ui.screen_ble_settings.screen = lv_obj_create(NULL);
    lv_obj_set_scrollbar_mode(ui.screen_ble_settings.screen, LV_SCROLLBAR_MODE_OFF);

    // Create a list
    ui.screen_ble_settings.list = lv_list_create(ui.screen_ble_settings.screen);
    lv_obj_set_size(ui.screen_ble_settings.list, 150, 128);
    lv_obj_align(ui.screen_ble_settings.list, LV_ALIGN_CENTER, 0, 5);

    lv_list_add_text(ui.screen_ble_settings.list, LV_SYMBOL_SETTINGS "BLE Settings");
   
    // Main button style
    static lv_style_t button_style;
    lv_style_init(&button_style);
    lv_style_set_radius(&button_style, 3);
    lv_style_set_border_opa(&button_style, LV_OPA_COVER);
    lv_style_set_border_width(&button_style, 2);
    lv_style_set_border_color(&button_style, lv_color_black());
    lv_style_set_border_side(&button_style, LV_BORDER_SIDE_FULL);
    
    // Focused button style
    static lv_style_t button_style_focused;
    lv_style_init(&button_style_focused);
    lv_style_set_text_color(&button_style_focused, lv_color_white());
    lv_style_set_bg_color(&button_style_focused, lv_color_black());

    // List buttons
    //ui.screen_ble_settings.toggle = lv_list_add_btn(ui.screen_ble_settings.list, NULL, "Turn off");
    //lv_obj_add_style(ui.screen_ble_settings.toggle, &button_style, LV_PART_MAIN);
    //lv_obj_add_event_cb(ui.screen_ble_settings.toggle, screen_ble_settings.list_event_handler, LV_EVENT_CLICKED, NULL);
    //lv_obj_add_style(ui.screen_ble_settings.toggle, &button_style_focused, LV_STATE_FOCUSED);
    
    ui.screen_ble_settings.advertise = lv_list_add_btn(ui.screen_ble_settings.list, NULL, "Advertise");
    lv_obj_add_style(ui.screen_ble_settings.advertise, &button_style, LV_PART_MAIN);
    lv_obj_add_event_cb(ui.screen_ble_settings.advertise, screen_ble_settings_list_event_handler, LV_EVENT_CLICKED, NULL);
    lv_obj_add_style(ui.screen_ble_settings.advertise, &button_style_focused, LV_STATE_FOCUSED);
}

static void interface_init_screen_steps(){
    // Create the screen
    ui.screen_steps.screen = lv_obj_create(NULL);

    // Counter text
    ui.screen_steps.counter = lv_label_create(ui.screen_steps.screen);
    lv_label_set_long_mode(ui.screen_steps.counter, LV_LABEL_LONG_CLIP );   
    lv_label_set_text(ui.screen_steps.counter, "10,419");
    lv_obj_set_width(ui.screen_steps.counter, 128); 
    lv_obj_set_style_text_align(ui.screen_steps.counter, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(ui.screen_steps.counter, LV_ALIGN_TOP_MID, 0, 34);
    
    static lv_style_t screen_steps_counter_style;
    lv_style_init(&screen_steps_counter_style);
    lv_style_set_text_font(&screen_steps_counter_style, &lv_font_montserrat_40);
    lv_obj_add_style(ui.screen_steps.counter, &screen_steps_counter_style, LV_PART_MAIN);

    // Status text
    ui.screen_steps.status = lv_label_create(ui.screen_steps.screen);
    lv_label_set_long_mode(ui.screen_steps.status, LV_LABEL_LONG_CLIP );   
    lv_label_set_text(ui.screen_steps.status, "recording");
    lv_obj_set_width(ui.screen_steps.status, 128); 
    lv_obj_set_style_text_align(ui.screen_steps.status, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(ui.screen_steps.status, LV_ALIGN_CENTER, 0, 18);
    
    static lv_style_t screen_steps_status_style;
    lv_style_init(&screen_steps_status_style);
    lv_style_set_text_font(&screen_steps_status_style, &lv_font_montserrat_22);
    lv_obj_add_style(ui.screen_steps.status, &screen_steps_status_style, LV_PART_MAIN);

    // command text
    ui.screen_steps.command = lv_label_create(ui.screen_steps.screen);
    lv_label_set_long_mode(ui.screen_steps.command, LV_LABEL_LONG_CLIP );   
    lv_label_set_text(ui.screen_steps.command, "pause");
    lv_obj_set_width(ui.screen_steps.command, 128); 
    lv_obj_set_style_text_align(ui.screen_steps.command, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(ui.screen_steps.command, LV_ALIGN_BOTTOM_RIGHT, -6, -8);
    
    static lv_style_t screen_steps_command_style;
    lv_style_init(&screen_steps_command_style);
    lv_style_set_text_font(&screen_steps_command_style, &lv_font_montserrat_14);
    lv_obj_add_style(ui.screen_steps.command, &screen_steps_command_style, LV_PART_MAIN);

    // sync text
    ui.screen_steps.sync = lv_label_create(ui.screen_steps.screen);
    lv_label_set_long_mode(ui.screen_steps.sync, LV_LABEL_LONG_CLIP );   
    lv_label_set_text(ui.screen_steps.sync, "sync");
    lv_obj_set_width(ui.screen_steps.sync, 50); 
    lv_obj_set_style_text_align(ui.screen_steps.sync, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_align(ui.screen_steps.sync, LV_ALIGN_TOP_LEFT, 6, 8);
    
    static lv_style_t screen_steps_sync_style;
    lv_style_init(&screen_steps_sync_style);
    lv_style_set_text_font(&screen_steps_sync_style, &lv_font_montserrat_14);
    lv_obj_add_style(ui.screen_steps.sync, &screen_steps_sync_style, LV_PART_MAIN);
}

static void interface_init_screen_weather(){
    // Create the screen
    ui.screen_weather.screen = lv_obj_create(NULL);

    // temp text
    ui.screen_weather.temp = lv_label_create(ui.screen_weather.screen);
    lv_label_set_long_mode(ui.screen_weather.temp, LV_LABEL_LONG_CLIP );   
    lv_label_set_text(ui.screen_weather.temp, "21°C");
    lv_obj_set_width(ui.screen_weather.temp, 128); 
    lv_obj_set_style_text_align(ui.screen_weather.temp, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(ui.screen_weather.temp, LV_ALIGN_TOP_MID, -10, 5);
    
    static lv_style_t screen_weather_temp_style;
    lv_style_init(&screen_weather_temp_style);
    lv_style_set_text_font(&screen_weather_temp_style, &lv_font_montserrat_40);
    lv_obj_add_style(ui.screen_weather.temp, &screen_weather_temp_style, LV_PART_MAIN);

    // desc text
    ui.screen_weather.desc = lv_label_create(ui.screen_weather.screen);
    lv_label_set_long_mode(ui.screen_weather.desc, LV_LABEL_LONG_SCROLL_CIRCULAR );   
    lv_label_set_text(ui.screen_weather.desc, "Cloudy with a chance of meatballs");
    lv_obj_set_width(ui.screen_weather.desc, 128); 
    lv_obj_set_style_text_align(ui.screen_weather.desc, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(ui.screen_weather.desc, LV_ALIGN_TOP_MID, 0, 40);
    
    static lv_style_t screen_weather_desc_style;
    lv_style_init(&screen_weather_desc_style);
    lv_style_set_text_font(&screen_weather_desc_style, &lv_font_montserrat_14);
    lv_obj_add_style(ui.screen_weather.desc, &screen_weather_desc_style, LV_PART_MAIN);


    // Humidity text
    lv_obj_t* humidity_simple = lv_label_create(ui.screen_weather.screen);
    lv_label_set_long_mode(humidity_simple, LV_LABEL_LONG_CLIP );   
    lv_label_set_text(humidity_simple, "Humidity:");
    //lv_obj_set_width(humidity_simple, 50); 
    lv_obj_set_style_text_align(humidity_simple, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_align(humidity_simple, LV_ALIGN_LEFT_MID, 5, 10);

    ui.screen_weather.humidity = lv_label_create(ui.screen_weather.screen);
    lv_label_set_long_mode(ui.screen_weather.humidity, LV_LABEL_LONG_CLIP );   
    lv_label_set_text(ui.screen_weather.humidity, "XX%");
    lv_obj_set_width(ui.screen_weather.humidity, 70); 
    lv_obj_set_style_text_align(ui.screen_weather.humidity, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(ui.screen_weather.humidity, LV_ALIGN_RIGHT_MID, -5, 10);
    
    static lv_style_t humidity_style;
    lv_style_init(&humidity_style);
    lv_style_set_text_font(&humidity_style, &lv_font_montserrat_14);
    lv_obj_add_style(ui.screen_weather.humidity, &humidity_style, LV_PART_MAIN);
    lv_obj_add_style(humidity_simple, &humidity_style, LV_PART_MAIN);

    // wind text
    lv_obj_t* wind_simple = lv_label_create(ui.screen_weather.screen);
    lv_label_set_long_mode(wind_simple, LV_LABEL_LONG_CLIP );   
    lv_label_set_text(wind_simple, "Wind:");
    //lv_obj_set_width(wind_simple, 50); 
    lv_obj_set_style_text_align(wind_simple, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_align(wind_simple, LV_ALIGN_LEFT_MID, 5, 30);
    
    ui.screen_weather.wind = lv_label_create(ui.screen_weather.screen);
    lv_label_set_long_mode(ui.screen_weather.wind, LV_LABEL_LONG_CLIP );   
    lv_label_set_text(ui.screen_weather.wind, "Xkph XX");
    lv_obj_set_width(ui.screen_weather.wind, 70); 
    lv_obj_set_style_text_align(ui.screen_weather.wind, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(ui.screen_weather.wind, LV_ALIGN_RIGHT_MID, -5, 30);
    
    static lv_style_t screen_weather_wind_style;
    lv_style_init(&screen_weather_wind_style);
    lv_style_set_text_font(&screen_weather_wind_style, &lv_font_montserrat_14);
    lv_obj_add_style(ui.screen_weather.wind, &screen_weather_wind_style, LV_PART_MAIN);
    lv_obj_add_style(wind_simple, &screen_weather_wind_style, LV_PART_MAIN);

    // loc text
    ui.screen_weather.loc = lv_label_create(ui.screen_weather.screen);
    lv_label_set_long_mode(ui.screen_weather.loc, LV_LABEL_LONG_CLIP );   
    lv_label_set_text(ui.screen_weather.loc, "London");
    lv_obj_set_width(ui.screen_weather.loc, 128); 
    lv_obj_set_style_text_align(ui.screen_weather.loc, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(ui.screen_weather.loc, LV_ALIGN_BOTTOM_MID, 0, 0);
    
    static lv_style_t screen_weather_loc_style;
    lv_style_init(&screen_weather_loc_style);
    lv_style_set_text_font(&screen_weather_loc_style, &lv_font_montserrat_14);
    lv_obj_add_style(ui.screen_weather.loc, &screen_weather_loc_style, LV_PART_MAIN);
}

void interface_weather_update_callback(const struct gb_message_t *gb_message){
    struct gb_weather_t gb = gb_message->data.gb_weather;
    int temp = gb.temp - 273;
    lv_label_set_text_fmt(ui.screen_weather.temp, "%d°C", temp);
    lv_label_set_text(ui.screen_weather.desc, gb.txt ? gb.txt : "unknown");
    lv_label_set_text_fmt(ui.screen_weather.humidity, "%d", gb.hum);

    // int wind = atoi(get_str_value_from_key(gb_command, "wind"));
    // int wdir = atoi(get_str_value_from_key(gb_command, "wdir"));

    // char wdir_fmt[5];
    // switch (wdir)
    // {
    // case 0:
    //     strcpy(wdir_fmt, "N");
    //     break;
    // case 45:
    //     strcpy(wdir_fmt, "NE");
    //     break;
    // case 90:
    //     strcpy(wdir_fmt, "E");
    //     break;
    // case 135:
    //     strcpy(wdir_fmt, "SE");
    //     break;
    // case 180:
    //     strcpy(wdir_fmt, "S");
    //     break;
    // case 225:
    //     strcpy(wdir_fmt, "SW");
    //     break;
    // case 270:
    //     strcpy(wdir_fmt, "W");
    //     break;
    // case 315:
    //     strcpy(wdir_fmt, "NW");
    //     break;
    // default:
    //     strcpy(wdir_fmt, "--");
    //     break;
    // }
    lv_label_set_text_fmt(ui.screen_weather.wind, "%dkph %d", gb.wind, gb.code);

    lv_label_set_text(ui.screen_weather.loc, gb.loc ? gb.loc : "unknown");

    change_screen_state(S_WEATHER);
}

// extern const lv_img_dsc_t qr_code_1;

// static void interface_init_screen_qr_code(){
//     // Create the screen
//     ui.screen_qr_code = lv_obj_create(NULL);
//     lv_obj_set_scrollbar_mode(ui.screen_qr_code, LV_SCROLLBAR_MODE_OFF);


//     lv_obj_t * qr_code = lv_img_create(ui.screen_qr_code);

//     /*From variable*/
//     lv_img_set_src(qr_code, &qr_code_1);
//     lv_obj_align(qr_code, LV_ALIGN_CENTER,0,0);
//     lv_obj_set_size(qr_code, 128,128);

//     //lv_img_set_zoom(qr_code, 128);

// }

// void interface_load_notif_screen(){
//     if(screen_index >= 0){
//       prev_screen_index = screen_index; //save what screen we were on
//       screen_index = -1; 
//     }
//     lv_scr_load(ui.screen_notification);
// }

// void interface_load_call_screen(){
//     if(screen_index >= 0){
//       prev_screen_index = screen_index; //save what screen we were on
//       screen_index = -1; 
//     }
//     lv_scr_load(ui.screen_call.screen);
// }

// static int settings_focus_index = 0; // will start on the settings text, not the first button
// static int ble_settings_focus_index = 0;


static void change_settings_list_focus(int direction, int * focus_index, lv_obj_t * list){
    int number_of_settings = lv_obj_get_child_cnt(list) - 1;

    if(*focus_index == 0){ // none selected
        *focus_index = direction == 1 ? 1 : number_of_settings;
    } else{
        lv_obj_t * old_focused = lv_obj_get_child(list, *focus_index);
        lv_obj_clear_state(old_focused, LV_STATE_FOCUSED);
        
        *focus_index += direction;

        if(*focus_index == 0){
            *focus_index = number_of_settings;
        } else if(*focus_index == number_of_settings + 1){
            *focus_index = 1;
        }
    }
  
    // focus the new one
    lv_obj_t * newly_focused = lv_obj_get_child(list, *focus_index);
    lv_obj_add_state(newly_focused, LV_STATE_FOCUSED);
    lv_obj_scroll_to_view(newly_focused, LV_ANIM_OFF);
}


#define NOTIFICATION_SCROLL_AMOUNT 30

void ui_button_0_callback(void){
    if(state_machine_is_state(S_SETTINGS)){
        if(ui.screen_settings.focus_index >= 1 && ui.screen_settings.focus_index < lv_obj_get_child_cnt(ui.screen_settings.list)){
            lv_obj_t * currently_focused = lv_obj_get_child(ui.screen_settings.list, ui.screen_settings.focus_index);
            lv_event_send(currently_focused, LV_EVENT_CLICKED, NULL);
        }
    } else if(state_machine_is_state(S_BLE_SETTINGS) ){
        if(ui.screen_ble_settings.focus_index >= 1 && ui.screen_ble_settings.focus_index < lv_obj_get_child_cnt(ui.screen_ble_settings.list)){
            lv_obj_t * currently_focused = lv_obj_get_child(ui.screen_ble_settings.list, ui.screen_ble_settings.focus_index);
            lv_event_send(currently_focused, LV_EVENT_CLICKED, NULL);
        }
    } else if(state_machine_is_state(S_MUSIC)){
        if(ui.screen_music.state_toggle){
            ui.screen_music.state_toggle = false;
            ble_send_command_music_play();
            ble_send_command_warn_msg("sending play");
        } else{
            ui.screen_music.state_toggle = true;
            ble_send_command_music_pause();
            ble_send_command_warn_msg("sending pause");
        }
    }
    // Raise semaphore to signal display update wanted
    k_sem_give(&display_update_semaphore);
}

void ui_button_1_callback(void){
    if (state_machine_is_state(S_TIME)){
        change_screen_state(S_ANALOG_TIME);
    } else if (state_machine_is_state(S_ANALOG_TIME)){
        change_screen_state(S_MUSIC);
    } else if (state_machine_is_state(S_MUSIC)){
        change_screen_state(S_WEATHER);
    } else if (state_machine_is_state(S_WEATHER)){
        change_screen_state(S_SETTINGS);
    } else if (state_machine_is_state(S_SETTINGS)){
        change_screen_state(S_TIME);
    } else if (state_machine_is_state(S_BLE_SETTINGS)){
        change_screen_state(S_SETTINGS);
    } else if (state_machine_is_state(S_NOTIFICATION)){
        change_screen_state(S_TIME);
    }
    k_sem_give(&display_update_semaphore);
}

void ui_button_2_callback(void){
    if(state_machine_is_state(S_SETTINGS) ){
      change_settings_list_focus(1, &ui.screen_settings.focus_index, ui.screen_settings.list);
    } else if(state_machine_is_state(S_BLE_SETTINGS) ){
      change_settings_list_focus(1, &ui.screen_ble_settings.focus_index, ui.screen_ble_settings.list);
    } else if(state_machine_is_state(S_NOTIFICATION) ){
      lv_obj_scroll_by(ui.screen_notification.body, 0, -1*NOTIFICATION_SCROLL_AMOUNT, LV_ANIM_OFF);
    } else if(state_machine_is_state(S_MUSIC)){
      ble_send_command_volume_down();
    }
    k_sem_give(&display_update_semaphore);
}

void ui_button_3_callback(void){
    if(state_machine_is_state(S_SETTINGS)){
        change_settings_list_focus(-1,  &ui.screen_settings.focus_index, ui.screen_settings.list);
    } else if(state_machine_is_state(S_BLE_SETTINGS)){
        change_settings_list_focus(-1,  &ui.screen_ble_settings.focus_index, ui.screen_ble_settings.list);
    } else if(state_machine_is_state(S_NOTIFICATION) ){
        lv_obj_scroll_by(ui.screen_notification.body, 0, NOTIFICATION_SCROLL_AMOUNT, LV_ANIM_OFF);
    } else if(state_machine_is_state(S_MUSIC)){
        ble_send_command_volume_up();
    }
    k_sem_give(&display_update_semaphore);
}




#define REFRESH_SEMAPHORE_STACK_SIZE 128
K_THREAD_STACK_DEFINE(refresh_semaphore_stack, REFRESH_SEMAPHORE_STACK_SIZE);
struct k_thread refresh_semaphore_thread_data;
static void increment_semaphore(void *a, void *b, void *c){
    while(true){
        // Signal we want a display update
        k_sem_give(&display_update_semaphore);
        k_msleep(fps_wait_time);
    }
}

#define DISPLAY_UPDATE_STACK_SIZE 8000
K_THREAD_STACK_DEFINE(display_update_stack, DISPLAY_UPDATE_STACK_SIZE);
struct k_thread display_update_thread_data;

static void lvgl_update(void *a, void *b, void *c){
    while(true){
        lv_task_handler();
        k_sem_take(&display_update_semaphore, K_FOREVER);
    }
}

void display_init(void)
{   
    LOG_INF("Initializing display");

    static const struct device *display_dev;

    display_dev = DEVICE_DT_GET(DT_CHOSEN(zephyr_display));

    if (!device_is_ready(display_dev)) {
        LOG_ERR("Device not ready, aborting test");
        return;
    } else {
        LOG_INF("Display is ready");
    }

    k_sem_init(&display_update_semaphore, 0, 1);
    
    interface_init_screen_time();
    interface_init_screen_notification();
    interface_init_screen_analog_clock();
    interface_init_screen_music();
    interface_init_screen_settings();
    interface_init_screen_ble_settings();
    interface_init_screen_steps();
    interface_init_screen_weather();
    interface_init_screen_call();

    // Start on this screen
    change_screen_state(S_TIME);

    //Start a refresh thread
    k_tid_t lvgl_update_thread_id = k_thread_create(&display_update_thread_data, 
                                display_update_stack,
                                K_THREAD_STACK_SIZEOF(display_update_stack),
                                lvgl_update,
                                NULL, NULL, NULL,
                                -1, 0, K_NO_WAIT);
    k_thread_name_set(lvgl_update_thread_id, "lvgl_update");

    //Start a thread to increment semaphore
    k_tid_t lvgl_semaphore_thread_id = k_thread_create(&refresh_semaphore_thread_data, 
                                refresh_semaphore_stack,
                                K_THREAD_STACK_SIZEOF(refresh_semaphore_stack),
                                increment_semaphore,
                                NULL, NULL, NULL,
                                -1, 0, K_NO_WAIT);
    k_thread_name_set(lvgl_semaphore_thread_id, "lvgl_semaphore");
}
