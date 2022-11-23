#include <zephyr/zephyr.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/logging/log.h>
LOG_MODULE_DECLARE(main_app_log);
#include <zephyr/drivers/display.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>

#include "display.h"

#include <lvgl.h>
#include <stdio.h>
#include <string.h>
static uint32_t count;

static void anim_x_cb(void * var, int32_t v)
{
    lv_obj_set_x(var, v);
}

static void anim_size_cb(void * var, int32_t v)
{
    lv_obj_set_size(var, v, v);
}


extern const lv_font_t ds_digital_italics;
extern const lv_font_t ds_digital_bold_italics;
extern const lv_font_t ds_digital_bold_italics_60;
extern const lv_font_t ds_digital_bold_italics_48;
extern const lv_font_t ds_digital_bold_italics_36;
extern const lv_font_t ds_digital_bold_italics_24;
extern const lv_font_t ds_digital_bold_italics_18;
extern const lv_font_t ds_digital_bold_italics_12;
extern const lv_font_t pendule_ornamental_thin_digits;

extern const lv_font_t tall_thin_digits_54;
extern const lv_font_t tall_thin_digits_48;
extern const lv_font_t tall_thin_digits_38;
extern const lv_font_t tall_thin_digits_30;

// static void disp_update_orientation(enum display_orientation orientation) {
// 	lv_disp_t* lv_disp;
// 	const struct device *disp_dev;
// 	lv_disp_drv_t *lv_disp_drv;
//     struct display_capabilities cap; 

// 	lv_disp = lv_disp_get_default();
// 	disp_dev = lv_disp->driver->user_data;
// 	lv_disp_drv = &lv_disp->driver;

//     display_set_orientation(disp_dev,orientation);
//     display_get_capabilities(disp_dev, &cap); 

// 	if (cap.current_orientation == DISPLAY_ORIENTATION_ROTATED_90 ||
// 	     cap.current_orientation == DISPLAY_ORIENTATION_ROTATED_270) {
//         lv_disp_drv->rotated = 1;
// void display_init(void)
// {   
// 	LOG_INF("Initializeing display");

// 	char count_str[11] = {0};
// 	const struct device *display_dev;
// 	lv_obj_t *hello_world_label;
// 	lv_obj_t *count_label;
// 	display_dev = DEVICE_DT_GET(DT_CHOSEN(zephyr_display));

//     const struct device *gpio0_dev = DEVICE_DT_GET(DT_NODELABEL(gpio0));
//     if (!device_is_ready(gpio0_dev)) {
// 		LOG_ERR("Device not ready, aborting test");
// 		return;
// 	} else {
//         LOG_INF("gpio device ready");
//     }

// 	if (!device_is_ready(display_dev)) {
// 		LOG_ERR("Device not ready, aborting test");
// 		return;
// 	} else {
//         LOG_INF("Display is ready");
//     }

// //    gpio_pin_configure(gpio0_dev, 28, GPIO_OUTPUT);
//   //  gpio_pin_set(gpio0_dev, 28, 0);
//   //  gpio_pin_configure(gpio0_dev, 29, GPIO_OUTPUT);
//   //  gpio_pin_set(gpio0_dev, 29, 0);

//   //  gpio_pin_configure(gpio0_dev, 31, GPIO_OUTPUT);
//   //  gpio_pin_set(gpio0_dev, 31, 1);
//   //  gpio_pin_configure(gpio0_dev, 26, GPIO_OUTPUT);
//   //  gpio_pin_set(gpio0_dev, 26, 1);

//     // EXTMODE
//   //  gpio_pin_configure(gpio0_dev, 30, GPIO_OUTPUT);
    
//   //  #if DT_NODE_HAS_PROP(DT_CHOSEN(zephyr_display), extcomin_gpios)
//   //      gpio_pin_set(gpio0_dev, 30, 1);
//   //  #else
//   //      gpio_pin_set(gpio0_dev, 30, 0);
//   //  #endif

//     // display_set_orientation(display_dev, DISPLAY_ORIENTATION_ROTATED_180);
//     // lv_disp_set_rotation(lv_disp_get_default(), LV_DISP_ROT_180);
//     // disp_update_orientation(DISPLAY_ORIENTATION_ROTATED_180);

// 	// if (IS_ENABLED(CONFIG_LV_Z_POINTER_KSCAN)) {
// 	// 	lv_obj_t *hello_world_button;

// 	// 	hello_world_button = lv_btn_create(lv_scr_act());
// 	// 	lv_obj_align(hello_world_button, LV_ALIGN_CENTER, 0, 0);
// 	// 	hello_world_label = lv_label_create(hello_world_button);
// 	// } else {
// 	// 	hello_world_label = lv_label_create(lv_scr_act());
// 	// }

// 	// lv_label_set_text(hello_world_label, "Hello world!");
// 	// lv_obj_align(hello_world_label, LV_ALIGN_CENTER, 0, 0);

// 	// count_label = lv_label_create(lv_scr_act());
// 	// lv_obj_align(count_label, LV_ALIGN_BOTTOM_MID, 0, 0);

// 	// lv_task_handler();
// 	// display_blanking_off(display_dev);

//     // lv_obj_t * obj = lv_obj_create(lv_scr_act());
//     // lv_obj_set_style_bg_color(obj, lv_color_black(), 0);
//     // lv_obj_set_style_radius(obj, LV_RADIUS_CIRCLE, 0);

//     // lv_obj_align(obj, LV_ALIGN_LEFT_MID, 10, 0);

//     // lv_anim_t a;
//     // lv_anim_init(&a);
//     // lv_anim_set_var(&a, obj);
//     // lv_anim_set_values(&a, 10, 50);
//     // lv_anim_set_time(&a, 1000);
//     // lv_anim_set_playback_delay(&a, 100);
//     // lv_anim_set_playback_time(&a, 300);
//     // lv_anim_set_repeat_delay(&a, 500);
//     // lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
//     // lv_anim_set_path_cb(&a, lv_anim_path_ease_in_out);

//     // lv_anim_set_exec_cb(&a, anim_size_cb);
//     // lv_anim_start(&a);
//     // lv_anim_set_exec_cb(&a, anim_x_cb);
//     // lv_anim_set_values(&a, 10, 40);
//     // lv_anim_start(&a);

// 	// while (1) {
//     //     // LOG_INF("In loop");
// 	// 	if ((count % 10) == 0U) {
// 	// 		sprintf(count_str, "%d", count/10);
// 	// 		lv_label_set_text(count_label, count_str);
// 	// 	} 
//     //     // else if ((count % 4) == 0U) {
//     //     //     LOG_INF("Clearning screen");
//     //     //     lv_obj_clean(lv_scr_act());
//     //     // }
// 	// 	lv_task_handler();
// 	// 	++count;
// 	// 	k_sleep(K_MSEC(20));
// 	// }

//   interface_init_screen_time();
//   lv_scr_load(ui.screen_time);
//     while (1) {
//         // LOG_INF("In loop");
//         if ((count % 10) == 0U) {
//             sprintf(count_str, "%d", count/10);
//             lv_label_set_text(ui.screen_time_hours_mins, count_str);
//         } 
//         // else if ((count % 4) == 0U) {
//         //     LOG_INF("Clearning screen");
//         //     lv_obj_clean(lv_scr_act());
//         // }
//         lv_task_handler();
//         ++count;
//         k_sleep(K_MSEC(20));
//     }
// }

// #define LV_TIMER_HANDLER_NUM 490
// static void lv_timer_handler_cb(void * p_context){
//     lv_task_handler();
// }

// APP_TIMER_DEF(timer_id_interface_counter); 

// static void create_interface_timer()
// {
//     ret_code_t err_code;

//     err_code = app_timer_create(&timer_id_lv_tick_inc, APP_TIMER_MODE_REPEATED, lv_tick_inc_preloaded );
//     APP_ERROR_CHECK(err_code);
//     APP_ERROR_CHECK(app_timer_start(timer_id_lv_tick_inc, APP_TIMER_TICKS(LV_TICK_INC_NUM), NULL) );


//     err_code = app_timer_create(&timer_id_lv_timer_handler, APP_TIMER_MODE_REPEATED, lv_timer_handler_cb );
//     APP_ERROR_CHECK(err_code);
//     APP_ERROR_CHECK(app_timer_start(timer_id_lv_timer_handler, APP_TIMER_TICKS(LV_TIMER_HANDLER_NUM), NULL) );

// }

lv_ui ui;

//#include "ds_digital_italics.c"
// extern const lv_font_t ds_digital_italics;
// extern const lv_font_t ds_digital_bold_italics;
// extern const lv_font_t ds_digital_bold_italics_60;
// extern const lv_font_t ds_digital_bold_italics_48;
// extern const lv_font_t ds_digital_bold_italics_36;
// extern const lv_font_t ds_digital_bold_italics_24;
// extern const lv_font_t ds_digital_bold_italics_18;
// extern const lv_font_t ds_digital_bold_italics_12;
// extern const lv_font_t pendule_ornamental_thin_digits;

// extern const lv_font_t tall_thin_digits_54;
// extern const lv_font_t tall_thin_digits_48;
// extern const lv_font_t tall_thin_digits_38;
// extern const lv_font_t tall_thin_digits_30;



void interface_init_screen_time(){

    ui.screen_time = lv_obj_create(NULL);
    lv_obj_set_scrollbar_mode(ui.screen_time, LV_SCROLLBAR_MODE_OFF);


    static lv_point_t top_line_points[] = { {70, 48}, {128, 48} };

    lv_obj_t * top_line = lv_line_create(ui.screen_time);
    lv_line_set_points(top_line, top_line_points, 2); 

    
    // Hours and mins
    ui.screen_time_hours_mins = lv_label_create(ui.screen_time);
    lv_label_set_long_mode(ui.screen_time_hours_mins, LV_LABEL_LONG_WRAP );                     
    lv_label_set_text(ui.screen_time_hours_mins, "00:00");
    lv_obj_set_style_text_letter_space(ui.screen_time_hours_mins, 1,0);
    lv_obj_set_style_text_align(ui.screen_time_hours_mins, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_set_style_text_font(ui.screen_time_hours_mins, &tall_thin_digits_48, 0);
    lv_obj_align(ui.screen_time_hours_mins, LV_ALIGN_LEFT_MID, 2, 15);
    
      
    // Seconds
    ui.screen_time_seconds = lv_label_create(ui.screen_time);
    lv_label_set_text(ui.screen_time_seconds, "00");
    lv_obj_set_style_text_letter_space(ui.screen_time_seconds, -1, 0);
    lv_obj_set_style_text_align(ui.screen_time_seconds, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_style_text_font(ui.screen_time_seconds, &tall_thin_digits_30, 0);
    lv_obj_align(ui.screen_time_seconds, LV_ALIGN_RIGHT_MID, -2, 23);
    
    

     // Main button style
    static lv_style_t button_style;
    lv_style_init(&button_style);
    lv_style_set_radius(&button_style, 3);
    lv_style_set_border_opa(&button_style, LV_OPA_COVER);
    lv_style_set_border_width(&button_style, 2);
    lv_style_set_border_color(&button_style, lv_color_black());
    lv_style_set_border_side(&button_style, LV_BORDER_SIDE_FULL);
    
    lv_obj_t * dof_button = lv_btn_create(ui.screen_time);
    lv_obj_add_style(dof_button, &button_style, LV_PART_MAIN);
    lv_obj_align(dof_button, LV_ALIGN_TOP_LEFT, 3, 14);
    lv_obj_set_size(dof_button,  64, 36);


    // Day of the week
    ui.screen_time_day_of_week = lv_label_create(ui.screen_time);
    lv_label_set_text(ui.screen_time_day_of_week, "TUE");
    lv_obj_align(ui.screen_time_day_of_week, LV_ALIGN_TOP_LEFT, 6, 15);
    lv_obj_set_style_text_align(ui.screen_time_day_of_week, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_set_style_text_font(ui.screen_time_day_of_week, &ds_digital_bold_italics_36, 0);

    


    ui.screen_time_date = lv_label_create(ui.screen_time);
    //lv_label_set_text(ui.screen_time_date, "TUE");
    lv_obj_set_style_text_align(ui.screen_time_date, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_align(ui.screen_time_date, LV_ALIGN_BOTTOM_LEFT, 10, -2);
    lv_obj_set_style_text_font(ui.screen_time_date, &ds_digital_bold_italics_24, 0);


    static lv_point_t bot_line_points[] = { {0, 100}, {128, 100} };
    ui.screen_time_divider_line = lv_line_create(ui.screen_time);
    lv_line_set_points(ui.screen_time_divider_line, bot_line_points, 2); 

    
    int offset = -36;

    // Sync status
    ui.screen_time_last_sync = lv_label_create(ui.screen_time);
    lv_label_set_text(ui.screen_time_last_sync, "X");
    lv_obj_set_style_text_align(ui.screen_time_last_sync, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_style_text_font(ui.screen_time_last_sync, &ds_digital_bold_italics_12,0);
    lv_obj_align(ui.screen_time_last_sync, LV_ALIGN_TOP_RIGHT, -2, 14);

    lv_obj_t * last_sync_test = lv_label_create(ui.screen_time);
    lv_label_set_text(last_sync_test, "SNC");
    lv_obj_set_style_text_align(last_sync_test, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_set_style_text_font(last_sync_test, &ds_digital_bold_italics_12,0);
    lv_obj_align(last_sync_test, LV_ALIGN_TOP_RIGHT,offset,14);
    

    // BLE status
    ui.screen_time_ble_status = lv_label_create(ui.screen_time);
    lv_label_set_text(ui.screen_time_ble_status, "X");
    lv_obj_set_style_text_align(ui.screen_time_ble_status, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_style_text_font(ui.screen_time_ble_status, &ds_digital_bold_italics_12,0);
    lv_obj_align(ui.screen_time_ble_status, LV_ALIGN_TOP_RIGHT, -2, 24);

    lv_obj_t * status_text = lv_label_create(ui.screen_time);
    lv_label_set_text(status_text, "BLE");
    lv_obj_set_style_text_align(status_text, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_set_style_text_font(status_text, &ds_digital_bold_italics_12,0);
    lv_obj_align(status_text, LV_ALIGN_TOP_RIGHT, offset, 24);
    
    // Batt status
    ui.screen_time_batt_status = lv_label_create(ui.screen_time);
    lv_label_set_text(ui.screen_time_batt_status, "X");
    lv_obj_set_style_text_align(ui.screen_time_batt_status, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_style_text_font(ui.screen_time_batt_status, &ds_digital_bold_italics_12,0);
    lv_obj_align(ui.screen_time_batt_status, LV_ALIGN_TOP_RIGHT,-2, 36);

    lv_obj_t * batt_status_text = lv_label_create(ui.screen_time);
    lv_label_set_text(batt_status_text, "BAT");
    lv_obj_set_style_text_align(batt_status_text, LV_TEXT_ALIGN_LEFT, 0);
    lv_obj_set_style_text_font(batt_status_text, &ds_digital_bold_italics_12,0);
    lv_obj_align(batt_status_text, LV_ALIGN_TOP_RIGHT,offset,36 );

}

// int mod(int a, int b)
// {
//     int r = a % b;
//     return r < 0 ? r + b : r;
// }

// void interface_update_datetime_strings(){
//     lv_label_set_text(ui.screen_time_hours_mins,  nrf_cal_get_time_string(true));
//     lv_label_set_text(ui.screen_time_seconds,     nrf_cal_get_seconds_string(true));
//     lv_label_set_text(ui.screen_time_date,        nrf_cal_get_date_string(true));
//     lv_label_set_text(ui.screen_time_day_of_week, nrf_cal_get_dow_string(true));

//     struct tm * time = nrf_cal_get_time_calibrated();

//     lv_meter_set_indicator_end_value(ui.screen_analog_clock_meter, ui.screen_analog_clock_indic_min, time->tm_min);
//     lv_meter_set_indicator_end_value(ui.screen_analog_clock_meter, ui.screen_analog_clock_indic_hour, mod( ( (int) time->tm_hour) -1, 12) +1);
//     lv_label_set_text(ui.screen_analog_clock_seconds,     nrf_cal_get_seconds_string(true));

//     char * last_sync_time_text = nrf_cal_get_last_time_synced();
//     lv_label_set_text(ui.screen_time_last_sync,     last_sync_time_text   );

// }

// void interface_init_screen_notification(){

//     // Create the screen
//     ui.screen_notification = lv_obj_create(NULL);
//     lv_obj_set_scrollbar_mode(ui.screen_notification, LV_SCROLLBAR_MODE_OFF);

    
//     // Source text
//     ui.screen_notification_source = lv_label_create(ui.screen_notification);
//     lv_label_set_long_mode(ui.screen_notification_source, LV_LABEL_LONG_SCROLL_CIRCULAR );   
//     lv_label_set_text(ui.screen_notification_source, "WhatsApp");
//     lv_obj_set_size(ui.screen_notification_source, 128, 20 ); 
//     lv_obj_set_style_text_align(ui.screen_notification_source, LV_TEXT_ALIGN_LEFT, 0);
//     lv_obj_align(ui.screen_notification_source, LV_ALIGN_TOP_MID, 0, 10);
    
//     static lv_style_t screen_notification_source_style;
//     lv_style_init(&screen_notification_source_style);
//     lv_style_set_text_font(&screen_notification_source_style, &lv_font_montserrat_14);
//     lv_obj_add_style(ui.screen_notification_source, &screen_notification_source_style, LV_PART_MAIN);

//     static lv_point_t line_points[] = { {0, 0}, {128, 0} };
//     static lv_style_t style_line;
//     lv_style_init(&style_line);
//     lv_style_set_line_width(&style_line, 1);
//     lv_style_set_line_color(&style_line, lv_color_black());
//     lv_style_set_line_rounded(&style_line, false);

//     static lv_obj_t * source_line;
//     source_line = lv_line_create(ui.screen_notification_source);
//     lv_line_set_points(source_line, line_points, 2); 
//     lv_obj_add_style(source_line, &style_line, 0);
//     lv_obj_align(source_line, LV_ALIGN_BOTTOM_MID,0,-2);


//     // Title text
//     ui.screen_notification_title = lv_label_create(ui.screen_notification);
//     lv_label_set_long_mode(ui.screen_notification_title, LV_LABEL_LONG_SCROLL_CIRCULAR );   
//     lv_label_set_text(ui.screen_notification_title, "Important group chat");
//     lv_obj_set_size(ui.screen_notification_title, 128, 20 ); 
//     lv_obj_set_style_text_align(ui.screen_notification_title, LV_TEXT_ALIGN_LEFT, 0);
//     lv_obj_align(ui.screen_notification_title, LV_ALIGN_TOP_MID, 0, 32);
    
//     static lv_style_t screen_notification_title_style;
//     lv_style_init(&screen_notification_title_style);
//     lv_style_set_text_font(&screen_notification_title_style, &lv_font_montserrat_14);
//     lv_obj_add_style(ui.screen_notification_title, &screen_notification_title_style, LV_PART_MAIN);

//     //static lv_point_t line_points[] = { {0, 0}, {128, 0} };
//     //static lv_style_t style_line;
//     //lv_style_init(&style_line);
//     //lv_style_set_line_width(&style_line, 1);
//     //lv_style_set_line_color(&style_line, lv_color_black());
//     //lv_style_set_line_rounded(&style_line, false);

//     static lv_obj_t * title_line;
//     title_line = lv_line_create(ui.screen_notification_title);
//     lv_line_set_points(title_line, line_points, 2); 
//     lv_obj_add_style(title_line, &style_line, 0);
//     lv_obj_align(title_line, LV_ALIGN_BOTTOM_MID,0,-2);

//     // Body text
//     ui.screen_notification_body = lv_label_create(ui.screen_notification);
//     lv_label_set_long_mode(ui.screen_notification_body, LV_LABEL_LONG_WRAP );   
//     lv_label_set_text(ui.screen_notification_body, "Lorem Ipsum is simply dummy text of the printing and typesetting industry. Lorem Ipsum has been the industry's standard dummy text ever since the 1500s, when an unknown printer took a galley of type and scrambled it to make a type specimen book.  ");
//     lv_obj_set_width(ui.screen_notification_body, 128 ); 
//     lv_obj_set_height(ui.screen_notification_body, 80 ); 

//     lv_obj_set_style_text_align(ui.screen_notification_body, LV_TEXT_ALIGN_LEFT, 0);
//     lv_obj_align(ui.screen_notification_body, LV_ALIGN_BOTTOM_MID, 0, 10);
    
//     static lv_style_t screen_notification_body_style;
//     lv_style_init(&screen_notification_body_style);
//     lv_style_set_text_font(&screen_notification_body_style, &lv_font_montserrat_14);
//     lv_obj_add_style(ui.screen_notification_body, &screen_notification_body_style, LV_PART_MAIN);

//     lv_obj_add_flag(ui.screen_notification_body, LV_OBJ_FLAG_SCROLLABLE );

// }


// void interface_init_screen_call(){
//     // Create the screen
//     ui.screen_call = lv_obj_create(NULL);

//     lv_obj_t * call_icon = lv_label_create(ui.screen_call);
//     lv_label_set_text(call_icon, LV_SYMBOL_CALL);
//     lv_obj_align(call_icon, LV_ALIGN_TOP_LEFT, 0, 5);
    
//     static lv_style_t screen_call_icon;
//     lv_style_init(&screen_call_icon);
//     lv_style_set_text_font(&screen_call_icon, &lv_font_montserrat_40);
//     lv_obj_add_style(call_icon, &screen_call_icon, LV_PART_MAIN);
    
//     // Name text
//     ui.screen_call_name = lv_label_create(ui.screen_call);
//     lv_label_set_long_mode(ui.screen_call_name, LV_LABEL_LONG_CLIP   );   
//     lv_label_set_text(ui.screen_call_name, "Caller name");
//     lv_obj_set_width(ui.screen_call_name, 128); 
//     lv_obj_set_style_text_align(ui.screen_call_name, LV_TEXT_ALIGN_CENTER, 0);
//     lv_obj_align(ui.screen_call_name, LV_ALIGN_CENTER, 0, 0);
    
//     static lv_style_t screen_call_name_style;
//     lv_style_init(&screen_call_name_style);
//     lv_style_set_text_font(&screen_call_name_style, &lv_font_montserrat_22);
//     lv_obj_add_style(ui.screen_call_name, &screen_call_name_style, LV_PART_MAIN);

//     // Number text
//     ui.screen_call_number = lv_label_create(ui.screen_call);
//     lv_label_set_long_mode(ui.screen_call_number, LV_LABEL_LONG_CLIP   );   
//     lv_label_set_text(ui.screen_call_number, "+1234567890");
//     lv_obj_set_width(ui.screen_call_number, 128); 
//     lv_obj_set_style_text_align(ui.screen_call_number, LV_TEXT_ALIGN_CENTER, 0);
//     lv_obj_align(ui.screen_call_number, LV_ALIGN_CENTER, 0, 32);
    
//     static lv_style_t screen_call_number_style;
//     lv_style_init(&screen_call_number_style);
//     lv_style_set_text_font(&screen_call_number_style, &lv_font_montserrat_22);
//     lv_obj_add_style(ui.screen_call_number, &screen_call_number_style, LV_PART_MAIN);

//     // Cmd text
//     ui.screen_call_cmd = lv_label_create(ui.screen_call);
//     lv_label_set_long_mode(ui.screen_call_cmd, LV_LABEL_LONG_DOT  );   
//     lv_label_set_text(ui.screen_call_cmd, "Incoming");
//     lv_obj_set_width(ui.screen_call_cmd, 80); 
//     lv_obj_set_style_text_align(ui.screen_call_cmd, LV_TEXT_ALIGN_RIGHT, 0);
//     lv_obj_align(ui.screen_call_cmd, LV_ALIGN_TOP_RIGHT, 0, 16);
    
//     static lv_style_t screen_call_cmd_style;
//     lv_style_init(&screen_call_cmd_style);
//     lv_style_set_text_font(&screen_call_cmd_style, &lv_font_montserrat_22);
//     lv_obj_add_style(ui.screen_call_cmd, &screen_call_cmd_style, LV_PART_MAIN);
  
// }


// //#include "lv_lib_gif/lv_gif.h"



// //void interface_init_screen_gif_screen(lv_ui *ui){
// //  ui.screen_gif = lv_obj_create(NULL);

// //  extern const uint8_t example_gif_map[]; 
// //  static lv_obj_t * gif;
// //  gif = lv_gif_create_from_data(ui.screen_gif, example_gif_map);


// //  lv_obj_set_size(gif, 64, 64 ); 
// //  lv_obj_align(gif, LV_ALIGN_CENTER, 0, 0);


// //  lv_obj_t * img = lv_img_create(ui.screen_gif);

// //  extern const lv_img_dsc_t test_small;

// //  /*From variable*/
// //  lv_img_set_src(img, &test_small);


// //}


// static void set_value_analog_meter(void * indic, int32_t v)
// {
//     lv_meter_set_indicator_end_value(ui.screen_analog_clock_meter, indic, v);
// }

// void interface_init_screen_analog_clock(){
  
//     ui.screen_analog_clock = lv_obj_create(NULL);
//     lv_obj_set_scrollbar_mode(ui.screen_analog_clock, LV_SCROLLBAR_MODE_OFF);

//     ui.screen_analog_clock_meter = lv_meter_create(ui.screen_analog_clock);
//     lv_obj_set_size(ui.screen_analog_clock_meter, 140,140); 
//     lv_obj_align(ui.screen_analog_clock_meter, LV_ALIGN_CENTER, 0, 2);


//     /*Create a scale for the minutes*/
//     /*61 ticks in a 360 degrees range (the last and the first line overlaps)*/
//     lv_meter_scale_t * scale_min = lv_meter_add_scale(ui.screen_analog_clock_meter);
//     lv_meter_set_scale_ticks(ui.screen_analog_clock_meter, scale_min, 61, 1, 10, lv_color_black());
//     lv_meter_set_scale_range(ui.screen_analog_clock_meter, scale_min, 0, 60, 360, 270);

//     /*Create an other scale for the hours. It's only visual and contains only major ticks*/
//     lv_meter_scale_t * scale_hour = lv_meter_add_scale(ui.screen_analog_clock_meter);
//     lv_meter_set_scale_ticks(ui.screen_analog_clock_meter, scale_hour, 12, 0, 0, lv_color_black());               /*12 ticks*/
//     lv_meter_set_scale_major_ticks(ui.screen_analog_clock_meter, scale_hour, 1, 2, 10, lv_color_black(), 10);    /*Every tick is major*/
//     lv_meter_set_scale_range(ui.screen_analog_clock_meter, scale_hour, 1, 12, 330, 300);       /*[1..12] values in an almost full circle*/

//     ui.screen_analog_clock_indic_min = lv_meter_add_needle_line(ui.screen_analog_clock_meter, scale_min, 2, lv_color_black(), 0);

//     ui.screen_analog_clock_indic_hour = lv_meter_add_needle_line(ui.screen_analog_clock_meter, scale_hour, 3, lv_color_black(), -30);
    
//     //lv_meter_set_indicator_end_value(ui.screen_analog_clock_meter, ui.screen_analog_clock_indic_hour, 6);


//     ui.screen_analog_clock_seconds = lv_label_create(ui.screen_analog_clock);
//     lv_label_set_text(ui.screen_analog_clock_seconds, "31");
//     lv_obj_set_size(ui.screen_analog_clock_seconds, 30, 30 ); 
//     lv_obj_set_style_text_align(ui.screen_analog_clock_seconds, LV_TEXT_ALIGN_RIGHT, 0);
//     lv_obj_align(ui.screen_analog_clock_seconds, LV_ALIGN_BOTTOM_RIGHT, -5, 15);
    

// }



// void music_song_position_cb(void *p_context)
// {
//     if(!ui.screen_music_state_paused){ //if the song is playing
    
//       ui.screen_music_position_val += 1;

//       lv_label_set_text_fmt(ui.screen_music_position, "%d:%02d",ui.screen_music_position_val/60,ui.screen_music_position_val%60);

//       if(ui.screen_music_duration_val){
//         int percentage_complete = 100*ui.screen_music_position_val/ui.screen_music_duration_val;
//         percentage_complete = (int) fmin(fmax(percentage_complete, 0), 100);
//         lv_bar_set_value(ui.screen_music_bar, percentage_complete, LV_ANIM_OFF);

//         int x2 = ((lv_bar_t *)ui.screen_music_bar)->indic_area.x2;
//         lv_obj_set_x(ui.screen_music_position,fmax(x2-12,0));

//       }
//     }
  
// }


// APP_TIMER_DEF(screen_music_position_timer); 

// void interface_music_start_timer(){
//    ret_code_t err_code = app_timer_start(screen_music_position_timer, APP_TIMER_TICKS(1000), NULL);
//     APP_ERROR_CHECK(err_code);
// }

// void interface_music_stop_timer(){
//    ret_code_t err_code = app_timer_stop(screen_music_position_timer);
//     APP_ERROR_CHECK(err_code);
// }

// void interface_init_screen_music(){
//     // Create the screen
//     ui.screen_music = lv_obj_create(NULL);

//     // Song text
//     ui.screen_music_song = lv_label_create(ui.screen_music);
//     lv_label_set_long_mode(ui.screen_music_song, LV_LABEL_LONG_SCROLL_CIRCULAR );   
//     lv_label_set_text(ui.screen_music_song, "Unknown");
//     lv_obj_set_width(ui.screen_music_song, 128); 
//     lv_obj_set_style_text_align(ui.screen_music_song, LV_TEXT_ALIGN_CENTER, 0);
//     lv_obj_align(ui.screen_music_song, LV_ALIGN_TOP_MID, 0, 20);
    
//     static lv_style_t screen_music_song_style;
//     lv_style_init(&screen_music_song_style);
//     lv_style_set_text_font(&screen_music_song_style, &lv_font_montserrat_28);
//     lv_obj_add_style(ui.screen_music_song, &screen_music_song_style, LV_PART_MAIN);
    
//     // Artist text
//     ui.screen_music_artist = lv_label_create(ui.screen_music);
//     lv_label_set_long_mode(ui.screen_music_artist, LV_LABEL_LONG_SCROLL_CIRCULAR );   
//     lv_label_set_text(ui.screen_music_artist, "Unknown");
//     lv_obj_set_width(ui.screen_music_artist, 128); 
//     lv_obj_set_style_text_align(ui.screen_music_artist, LV_TEXT_ALIGN_CENTER, 0);
//     lv_obj_align(ui.screen_music_artist, LV_ALIGN_CENTER, 0, 0);
    
//     static lv_style_t screen_music_artist_style;
//     lv_style_init(&screen_music_artist_style);
//     lv_style_set_text_font(&screen_music_artist_style, &lv_font_montserrat_14);
//     lv_obj_add_style(ui.screen_music_artist, &screen_music_artist_style, LV_PART_MAIN);

//     // State text
//     ui.screen_music_state = lv_label_create(ui.screen_music);
//     lv_label_set_long_mode(ui.screen_music_state, LV_LABEL_LONG_SCROLL_CIRCULAR );   
//     lv_label_set_text(ui.screen_music_state, LV_SYMBOL_PLAY);
//     lv_obj_set_width(ui.screen_music_state, 64); 
//     lv_obj_set_style_text_align(ui.screen_music_state, LV_TEXT_ALIGN_LEFT, 0);
//     lv_obj_align(ui.screen_music_state, LV_ALIGN_LEFT_MID, 19, 25);
    
//     static lv_style_t screen_music_state_style;
//     lv_style_init(&screen_music_state_style);
//     lv_style_set_text_font(&screen_music_state_style, &lv_font_montserrat_14);
//     lv_obj_add_style(ui.screen_music_state, &screen_music_state_style, LV_PART_MAIN);

//     ui.screen_music_state_paused = 1;
//     ui.screen_music_state_toggle = 1;



//     // Bar
//     static lv_style_t style_bg;
//     static lv_style_t style_indic;

//     lv_style_init(&style_bg);
//     lv_style_set_border_color(&style_bg, lv_color_black());
//     lv_style_set_border_width(&style_bg, 2);
//     //lv_style_set_pad_all(&style_bg, 6); /*To make the indicator smaller*/
//     //lv_style_set_radius(&style_bg, 6);

//     //lv_style_set_anim_time(&style_bg, 1000);

//     lv_style_init(&style_indic);
//     //lv_style_set_bg_opa(&style_indic, LV_OPA_COVER);
//     lv_style_set_bg_color(&style_indic, lv_color_black());
//     lv_style_set_radius(&style_indic, 3);

//     ui.screen_music_bar = lv_bar_create(ui.screen_music);
//     //lv_obj_remove_style_all(ui.screen_music_bar);  /*To have a clean start*/
//     lv_obj_add_style(ui.screen_music_bar, &style_bg, LV_PART_MAIN );
//     lv_obj_add_style(ui.screen_music_bar, &style_indic, LV_PART_INDICATOR);

//     lv_obj_set_size(ui.screen_music_bar, 90, 10);
//     lv_obj_align(ui.screen_music_bar, LV_ALIGN_BOTTOM_MID, 0, -20);
//     lv_bar_set_value(ui.screen_music_bar, 0, LV_ANIM_OFF);

//     //lv_obj_set_size(bar, 200, 20);
//     //lv_obj_center(bar);
//     //lv_bar_set_value(bar, 100, LV_ANIM_ON);

    
//     // Position text
//     ui.screen_music_position = lv_label_create(ui.screen_music);
//     lv_label_set_long_mode(ui.screen_music_position, LV_LABEL_LONG_SCROLL_CIRCULAR );   
//     lv_label_set_text(ui.screen_music_position, "");
//     //lv_obj_set_width(ui.screen_music_position, 40); 
//     lv_obj_set_style_text_align(ui.screen_music_position, LV_TEXT_ALIGN_LEFT, 0);
//     //lv_obj_align(ui.screen_music_position, LV_ALIGN_BOTTOM_MID, 0, 0);
//     lv_obj_set_y(ui.screen_music_position,108);
    
//     static lv_style_t screen_music_position_style;
//     lv_style_init(&screen_music_position_style);
//     lv_style_set_text_font(&screen_music_position_style, &lv_font_montserrat_14);
//     lv_obj_add_style(ui.screen_music_position, &screen_music_position_style, LV_PART_MAIN);
    
//     ui.screen_music_position_val = 0;
//     //lv_timer_t * screen_music_position_timer = lv_timer_create(music_song_position_cb, 1000, NULL);

//     ret_code_t err_code = app_timer_create(&screen_music_position_timer,
//                                 APP_TIMER_MODE_REPEATED,
//                                 music_song_position_cb);
//     APP_ERROR_CHECK(err_code);


//     // Duration text
//     ui.screen_music_duration = lv_label_create(ui.screen_music);
//     lv_label_set_long_mode(ui.screen_music_duration, LV_LABEL_LONG_SCROLL_CIRCULAR );   
//     lv_label_set_text(ui.screen_music_duration, "");
//     lv_obj_set_width(ui.screen_music_duration, 50); 
//     lv_obj_set_style_text_align(ui.screen_music_duration, LV_TEXT_ALIGN_RIGHT, 0);
//     lv_obj_align(ui.screen_music_duration, LV_ALIGN_RIGHT_MID, -19, 25);
    
//     static lv_style_t screen_music_duration_style;
//     lv_style_init(&screen_music_duration_style);
//     lv_style_set_text_font(&screen_music_duration_style, &lv_font_montserrat_14);
//     lv_obj_add_style(ui.screen_music_duration, &screen_music_duration_style, LV_PART_MAIN);
    
//     ui.screen_music_position_val = 0;

// }


// void lv_set_btn_text(lv_obj_t * btn, const char * text){
//   for(int i = 0; i < lv_obj_get_child_cnt(btn); i++) {
//       lv_obj_t * child = lv_obj_get_child(btn, i);
//       if(lv_obj_check_type(child, &lv_label_class)) {
//           lv_label_set_text(child, text);
//       }
//   }
// }


// static void screen_settings_list_event_handler(lv_event_t * e)
// {
//     lv_event_code_t code = lv_event_get_code(e);
//     lv_obj_t * obj = lv_event_get_target(e);
//     if(code == LV_EVENT_CLICKED) {
//             NRF_LOG_INFO("Clicked: %s", lv_list_get_btn_text(ui.screen_settings_list, obj));
//     }

//     if(obj == ui.screen_settings_silence){
//       if(silenced){
//         silenced = false;
//         lv_label_set_text(ui.screen_settings_silence_state_icon, LV_SYMBOL_VOLUME_MAX);

//       }else{
//         silenced = true;
//         lv_label_set_text(ui.screen_settings_silence_state_icon, LV_SYMBOL_MUTE);
//       }
//     }

//     if(obj == ui.screen_settings_bluetooth){
//       lv_scr_load(ui.screen_ble_settings);
//     }

// }


// void interface_init_screen_settings(){
//     // Create the screen
  
//     ui.screen_settings = lv_obj_create(NULL);
//     lv_obj_set_scrollbar_mode(ui.screen_settings, LV_SCROLLBAR_MODE_OFF);



//     /*Create a list*/
//     ui.screen_settings_list = lv_list_create(ui.screen_settings);
//     lv_obj_set_size(ui.screen_settings_list, 150, 128);
//     lv_obj_align(ui.screen_settings_list, LV_ALIGN_CENTER, 0, 5);

//     lv_list_add_text(ui.screen_settings_list, LV_SYMBOL_SETTINGS " Settings");
   
//     // Main button style
//     static lv_style_t button_style;
//     lv_style_init(&button_style);
//     lv_style_set_radius(&button_style, 3);
//     lv_style_set_border_opa(&button_style, LV_OPA_COVER);
//     lv_style_set_border_width(&button_style, 2);
//     lv_style_set_border_color(&button_style, lv_color_black());
//     lv_style_set_border_side(&button_style, LV_BORDER_SIDE_FULL);
    
//     // Focused button style
//     static lv_style_t button_style_focused;
//     lv_style_init(&button_style_focused);
//     lv_style_set_text_color(&button_style_focused, lv_color_white());
//     lv_style_set_bg_color(&button_style_focused, lv_color_black());

//     // List buttons
//     ui.screen_settings_silence = lv_list_add_btn(ui.screen_settings_list, NULL, "Silence" );
//     lv_obj_add_style(ui.screen_settings_silence, &button_style, LV_PART_MAIN);
//     lv_obj_add_event_cb(ui.screen_settings_silence, screen_settings_list_event_handler, LV_EVENT_CLICKED, NULL);
//     lv_obj_add_style(ui.screen_settings_silence, &button_style_focused, LV_STATE_FOCUSED);
//     ui.screen_settings_silence_state_icon = lv_label_create(ui.screen_settings_silence);
//     lv_label_set_text(ui.screen_settings_silence_state_icon, LV_SYMBOL_VOLUME_MAX);

//     ui.screen_settings_invert_colour = lv_list_add_btn(ui.screen_settings_list, NULL, "Inverted");
//     lv_obj_add_style(ui.screen_settings_invert_colour, &button_style, LV_PART_MAIN);
//     lv_obj_add_event_cb(ui.screen_settings_invert_colour, screen_settings_list_event_handler, LV_EVENT_CLICKED, NULL);
//     lv_obj_add_style(ui.screen_settings_invert_colour, &button_style_focused, LV_STATE_FOCUSED);
//     //lv_obj_add_state(ui.screen_settings_invert_colour, LV_STATE_FOCUSED);
    
//     ui.screen_settings_bluetooth = lv_list_add_btn(ui.screen_settings_list, NULL, "Bluetooth");
//     lv_obj_add_style(ui.screen_settings_bluetooth, &button_style, LV_PART_MAIN);
//     lv_obj_add_event_cb(ui.screen_settings_bluetooth, screen_settings_list_event_handler, LV_EVENT_CLICKED, NULL);
//     lv_obj_add_style(ui.screen_settings_bluetooth, &button_style_focused, LV_STATE_FOCUSED);

//     ui.screen_settings_test_1 = lv_list_add_btn(ui.screen_settings_list, NULL, "Test 1");
//     lv_obj_add_style(ui.screen_settings_test_1, &button_style, LV_PART_MAIN);
//     lv_obj_add_event_cb(ui.screen_settings_test_1, screen_settings_list_event_handler, LV_EVENT_CLICKED, NULL);
//     lv_obj_add_style(ui.screen_settings_test_1, &button_style_focused, LV_STATE_FOCUSED);

//     ui.screen_settings_test_2 = lv_list_add_btn(ui.screen_settings_list, NULL, "Test 2");
//     lv_obj_add_style(ui.screen_settings_test_2, &button_style, LV_PART_MAIN);
//     lv_obj_add_event_cb(ui.screen_settings_test_2, screen_settings_list_event_handler, LV_EVENT_CLICKED, NULL);
//     lv_obj_add_style(ui.screen_settings_test_2, &button_style_focused, LV_STATE_FOCUSED);
  
// }


// static void screen_ble_settings_list_event_handler(lv_event_t * e)
// {
//     lv_event_code_t code = lv_event_get_code(e);
//     lv_obj_t * obj = lv_event_get_target(e);
//     if(code == LV_EVENT_CLICKED) {
//         NRF_LOG_INFO("Clicked: %s", lv_list_get_btn_text(ui.screen_ble_settings_list, obj));
//     }

//     //if(obj == ui.screen_ble_settings_toggle){
//         //if(ble_enabled){
//         //  ble_enabled = false;
          
//         //} else{
//         //  ble_enabled = true;
//         //}
//     //}

//     if(obj == ui.screen_ble_settings_advertise){
//         ble_interface_advertising_start();
//     }

// }



// void interface_init_screen_ble_settings(){
//     // Create the screen
 
//     ui.screen_ble_settings = lv_obj_create(NULL);
//     lv_obj_set_scrollbar_mode(ui.screen_ble_settings, LV_SCROLLBAR_MODE_OFF);

//     /*Create a list*/
//     ui.screen_ble_settings_list = lv_list_create(ui.screen_ble_settings);
//     lv_obj_set_size(ui.screen_ble_settings_list, 150, 128);
//     lv_obj_align(ui.screen_ble_settings_list, LV_ALIGN_CENTER, 0, 5);

//     lv_list_add_text(ui.screen_ble_settings_list, LV_SYMBOL_SETTINGS "BLE Settings");
   
//     // Main button style
//     static lv_style_t button_style;
//     lv_style_init(&button_style);
//     lv_style_set_radius(&button_style, 3);
//     lv_style_set_border_opa(&button_style, LV_OPA_COVER);
//     lv_style_set_border_width(&button_style, 2);
//     lv_style_set_border_color(&button_style, lv_color_black());
//     lv_style_set_border_side(&button_style, LV_BORDER_SIDE_FULL);
    
//     // Focused button style
//     static lv_style_t button_style_focused;
//     lv_style_init(&button_style_focused);
//     lv_style_set_text_color(&button_style_focused, lv_color_white());
//     lv_style_set_bg_color(&button_style_focused, lv_color_black());

//     // List buttons
//     //ui.screen_ble_settings_toggle = lv_list_add_btn(ui.screen_ble_settings_list, NULL, "Turn off");
//     //lv_obj_add_style(ui.screen_ble_settings_toggle, &button_style, LV_PART_MAIN);
//     //lv_obj_add_event_cb(ui.screen_ble_settings_toggle, screen_ble_settings_list_event_handler, LV_EVENT_CLICKED, NULL);
//     //lv_obj_add_style(ui.screen_ble_settings_toggle, &button_style_focused, LV_STATE_FOCUSED);
    
//     ui.screen_ble_settings_advertise = lv_list_add_btn(ui.screen_ble_settings_list, NULL, "Advertise");
//     lv_obj_add_style(ui.screen_ble_settings_advertise, &button_style, LV_PART_MAIN);
//     lv_obj_add_event_cb(ui.screen_ble_settings_advertise, screen_ble_settings_list_event_handler, LV_EVENT_CLICKED, NULL);
//     lv_obj_add_style(ui.screen_ble_settings_advertise, &button_style_focused, LV_STATE_FOCUSED);
  
// }

// static void interface_init_screen_steps(){
//     // Create the screen
//     ui.screen_steps = lv_obj_create(NULL);

//     // Counter text
//     ui.screen_steps_counter = lv_label_create(ui.screen_steps);
//     lv_label_set_long_mode(ui.screen_steps_counter, LV_LABEL_LONG_CLIP );   
//     lv_label_set_text(ui.screen_steps_counter, "10,419");
//     lv_obj_set_width(ui.screen_steps_counter, 128); 
//     lv_obj_set_style_text_align(ui.screen_steps_counter, LV_TEXT_ALIGN_CENTER, 0);
//     lv_obj_align(ui.screen_steps_counter, LV_ALIGN_TOP_MID, 0, 34);
    
//     static lv_style_t screen_steps_counter_style;
//     lv_style_init(&screen_steps_counter_style);
//     lv_style_set_text_font(&screen_steps_counter_style, &lv_font_montserrat_40);
//     lv_obj_add_style(ui.screen_steps_counter, &screen_steps_counter_style, LV_PART_MAIN);

//     // Status text
//     ui.screen_steps_status = lv_label_create(ui.screen_steps);
//     lv_label_set_long_mode(ui.screen_steps_status, LV_LABEL_LONG_CLIP );   
//     lv_label_set_text(ui.screen_steps_status, "recording");
//     lv_obj_set_width(ui.screen_steps_status, 128); 
//     lv_obj_set_style_text_align(ui.screen_steps_status, LV_TEXT_ALIGN_CENTER, 0);
//     lv_obj_align(ui.screen_steps_status, LV_ALIGN_CENTER, 0, 18);
    
//     static lv_style_t screen_steps_status_style;
//     lv_style_init(&screen_steps_status_style);
//     lv_style_set_text_font(&screen_steps_status_style, &lv_font_montserrat_22);
//     lv_obj_add_style(ui.screen_steps_status, &screen_steps_status_style, LV_PART_MAIN);

//     // command text
//     ui.screen_steps_command = lv_label_create(ui.screen_steps);
//     lv_label_set_long_mode(ui.screen_steps_command, LV_LABEL_LONG_CLIP );   
//     lv_label_set_text(ui.screen_steps_command, "pause");
//     lv_obj_set_width(ui.screen_steps_command, 128); 
//     lv_obj_set_style_text_align(ui.screen_steps_command, LV_TEXT_ALIGN_RIGHT, 0);
//     lv_obj_align(ui.screen_steps_command, LV_ALIGN_BOTTOM_RIGHT, -6, -8);
    
//     static lv_style_t screen_steps_command_style;
//     lv_style_init(&screen_steps_command_style);
//     lv_style_set_text_font(&screen_steps_command_style, &lv_font_montserrat_14);
//     lv_obj_add_style(ui.screen_steps_command, &screen_steps_command_style, LV_PART_MAIN);

//     // sync text
//     ui.screen_steps_sync = lv_label_create(ui.screen_steps);
//     lv_label_set_long_mode(ui.screen_steps_sync, LV_LABEL_LONG_CLIP );   
//     lv_label_set_text(ui.screen_steps_sync, "sync");
//     lv_obj_set_width(ui.screen_steps_sync, 50); 
//     lv_obj_set_style_text_align(ui.screen_steps_sync, LV_TEXT_ALIGN_LEFT, 0);
//     lv_obj_align(ui.screen_steps_sync, LV_ALIGN_TOP_LEFT, 6, 8);
    
//     static lv_style_t screen_steps_sync_style;
//     lv_style_init(&screen_steps_sync_style);
//     lv_style_set_text_font(&screen_steps_sync_style, &lv_font_montserrat_14);
//     lv_obj_add_style(ui.screen_steps_sync, &screen_steps_sync_style, LV_PART_MAIN);
// }



// static void interface_init_screen_weather(){
//     // Create the screen
//     ui.screen_weather = lv_obj_create(NULL);

//     // temp text
//     ui.screen_weather_temp = lv_label_create(ui.screen_weather);
//     lv_label_set_long_mode(ui.screen_weather_temp, LV_LABEL_LONG_CLIP );   
//     lv_label_set_text(ui.screen_weather_temp, "21°C");
//     lv_obj_set_width(ui.screen_weather_temp, 128); 
//     lv_obj_set_style_text_align(ui.screen_weather_temp, LV_TEXT_ALIGN_CENTER, 0);
//     lv_obj_align(ui.screen_weather_temp, LV_ALIGN_TOP_MID, -10, 5);
    
//     static lv_style_t screen_weather_temp_style;
//     lv_style_init(&screen_weather_temp_style);
//     lv_style_set_text_font(&screen_weather_temp_style, &lv_font_montserrat_40);
//     lv_obj_add_style(ui.screen_weather_temp, &screen_weather_temp_style, LV_PART_MAIN);

//     // desc text
//     ui.screen_weather_desc = lv_label_create(ui.screen_weather);
//     lv_label_set_long_mode(ui.screen_weather_desc, LV_LABEL_LONG_SCROLL_CIRCULAR );   
//     lv_label_set_text(ui.screen_weather_desc, "Cloudy with a chance of meatballs");
//     lv_obj_set_width(ui.screen_weather_desc, 128); 
//     lv_obj_set_style_text_align(ui.screen_weather_desc, LV_TEXT_ALIGN_CENTER, 0);
//     lv_obj_align(ui.screen_weather_desc, LV_ALIGN_TOP_MID, 0, 40);
    
//     static lv_style_t screen_weather_desc_style;
//     lv_style_init(&screen_weather_desc_style);
//     lv_style_set_text_font(&screen_weather_desc_style, &lv_font_montserrat_14);
//     lv_obj_add_style(ui.screen_weather_desc, &screen_weather_desc_style, LV_PART_MAIN);


//     // humidity text

//     lv_obj_t* humidity_simple = lv_label_create(ui.screen_weather);
//     lv_label_set_long_mode(humidity_simple, LV_LABEL_LONG_CLIP );   
//     lv_label_set_text(humidity_simple, "Humidity:");
//     //lv_obj_set_width(humidity_simple, 50); 
//     lv_obj_set_style_text_align(humidity_simple, LV_TEXT_ALIGN_LEFT, 0);
//     lv_obj_align(humidity_simple, LV_ALIGN_LEFT_MID, 5, 10);


//     ui.screen_weather_humidity = lv_label_create(ui.screen_weather);
//     lv_label_set_long_mode(ui.screen_weather_humidity, LV_LABEL_LONG_CLIP );   
//     lv_label_set_text(ui.screen_weather_humidity, "XX%");
//     lv_obj_set_width(ui.screen_weather_humidity, 70); 
//     lv_obj_set_style_text_align(ui.screen_weather_humidity, LV_TEXT_ALIGN_RIGHT, 0);
//     lv_obj_align(ui.screen_weather_humidity, LV_ALIGN_RIGHT_MID, -5, 10);
    
//     static lv_style_t screen_weather_humidity_style;
//     lv_style_init(&screen_weather_humidity_style);
//     lv_style_set_text_font(&screen_weather_humidity_style, &lv_font_montserrat_14);
//     lv_obj_add_style(ui.screen_weather_humidity, &screen_weather_humidity_style, LV_PART_MAIN);
//     lv_obj_add_style(humidity_simple, &screen_weather_humidity_style, LV_PART_MAIN);


//     // wind text
//     lv_obj_t* wind_simple = lv_label_create(ui.screen_weather);
//     lv_label_set_long_mode(wind_simple, LV_LABEL_LONG_CLIP );   
//     lv_label_set_text(wind_simple, "Wind:");
//     //lv_obj_set_width(wind_simple, 50); 
//     lv_obj_set_style_text_align(wind_simple, LV_TEXT_ALIGN_LEFT, 0);
//     lv_obj_align(wind_simple, LV_ALIGN_LEFT_MID, 5, 30);
    
//     ui.screen_weather_wind = lv_label_create(ui.screen_weather);
//     lv_label_set_long_mode(ui.screen_weather_wind, LV_LABEL_LONG_CLIP );   
//     lv_label_set_text(ui.screen_weather_wind, "Xkph XX");
//     lv_obj_set_width(ui.screen_weather_wind, 70); 
//     lv_obj_set_style_text_align(ui.screen_weather_wind, LV_TEXT_ALIGN_RIGHT, 0);
//     lv_obj_align(ui.screen_weather_wind, LV_ALIGN_RIGHT_MID, -5, 30);
    
//     static lv_style_t screen_weather_wind_style;
//     lv_style_init(&screen_weather_wind_style);
//     lv_style_set_text_font(&screen_weather_wind_style, &lv_font_montserrat_14);
//     lv_obj_add_style(ui.screen_weather_wind, &screen_weather_wind_style, LV_PART_MAIN);
//     lv_obj_add_style(wind_simple, &screen_weather_wind_style, LV_PART_MAIN);



//     // loc text
//     ui.screen_weather_loc = lv_label_create(ui.screen_weather);
//     lv_label_set_long_mode(ui.screen_weather_loc, LV_LABEL_LONG_CLIP );   
//     lv_label_set_text(ui.screen_weather_loc, "London");
//     lv_obj_set_width(ui.screen_weather_loc, 128); 
//     lv_obj_set_style_text_align(ui.screen_weather_loc, LV_TEXT_ALIGN_CENTER, 0);
//     lv_obj_align(ui.screen_weather_loc, LV_ALIGN_BOTTOM_MID, 0, 0);
    
//     static lv_style_t screen_weather_loc_style;
//     lv_style_init(&screen_weather_loc_style);
//     lv_style_set_text_font(&screen_weather_loc_style, &lv_font_montserrat_14);
//     lv_obj_add_style(ui.screen_weather_loc, &screen_weather_loc_style, LV_PART_MAIN);


// }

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


// static int screen_index = 0;
// static int prev_screen_index;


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
//     lv_scr_load(ui.screen_call);
// }

// static int settings_focus_index = 0; // will start on the settings text, not the first button
// static int ble_settings_focus_index = 0;


// void interface_button_1_cb(uint8_t pin_no, uint8_t button_action){
//    if(button_action ==1){
  
    
//       if(lv_scr_act() == ui.screen_settings ){
//         if(settings_focus_index >= 1 && settings_focus_index < lv_obj_get_child_cnt(ui.screen_settings_list)){
//           lv_obj_t * currently_focused = lv_obj_get_child(ui.screen_settings_list, settings_focus_index);
//           lv_event_send(currently_focused, LV_EVENT_CLICKED, NULL);
//         }
//       }

//       if(lv_scr_act() == ui.screen_ble_settings ){
//         if(ble_settings_focus_index >= 1 && ble_settings_focus_index < lv_obj_get_child_cnt(ui.screen_ble_settings_list)){
//           lv_obj_t * currently_focused = lv_obj_get_child(ui.screen_ble_settings_list, ble_settings_focus_index);
//           lv_event_send(currently_focused, LV_EVENT_CLICKED, NULL);
//         }
//       }

//       if(lv_scr_act() == ui.screen_music){
//         if(ui.screen_music_state_toggle){
//             ble_send_command_music_play();
//         } else{
//           ble_send_command_music_pause();
//         }
//         ui.screen_music_state_toggle = !ui.screen_music_state_toggle;
//       }

   
//  }

//  lv_task_handler();

// }

// #define number_of_screens 7
// static lv_obj_t* screen_order[number_of_screens];

// void interface_button_2_cb(uint8_t pin_no, uint8_t button_action){

//   if(button_action == 1){

//       if(lv_scr_act() == ui.screen_ble_settings){
//         lv_scr_load(ui.screen_settings);

//       } else {
      
//         if (screen_index >= 0){
//           screen_index++;
//           screen_index %= number_of_screens;
//         } else{
//           screen_index = prev_screen_index; // we were on a temporary screen like notification
//         }


//         lv_scr_load(screen_order[screen_index]);
//       }
  
//   }

//   lv_task_handler();
// }


// static void change_settings_list_focus(int direction, int * focus_index, lv_obj_t * list){
//     int number_of_settings = lv_obj_get_child_cnt(list) - 1;

//     if(*focus_index == 0){ // none selected
//       *focus_index = direction == 1 ? 1 : number_of_settings;
//     } else{
//       lv_obj_t * old_focused = lv_obj_get_child(list, *focus_index);
//       lv_obj_clear_state(old_focused, LV_STATE_FOCUSED);
     
//       *focus_index += direction;

//       if(*focus_index == 0){
//         *focus_index = number_of_settings;
//       }
//       else if(*focus_index == number_of_settings + 1){
//         *focus_index = 1;
//       }

//     }
  
//     // focus the new one
//     lv_obj_t * newly_focused = lv_obj_get_child(list, *focus_index);
//     lv_obj_add_state(newly_focused, LV_STATE_FOCUSED);
//     lv_obj_scroll_to_view(newly_focused, LV_ANIM_OFF);




// }

// #define NOTIFICATION_SCROLL_AMOUNT 30

// void interface_button_3_cb(uint8_t pin_no, uint8_t button_action){
//   if(button_action ==1){
  
    
//     if(lv_scr_act() == ui.screen_settings ){
//       change_settings_list_focus(1, &settings_focus_index, ui.screen_settings_list);
//     }

//     if(lv_scr_act() == ui.screen_ble_settings ){
//       change_settings_list_focus(1, &ble_settings_focus_index, ui.screen_ble_settings_list);
//     }

//     if(lv_scr_act() == ui.screen_notification ){
//       lv_obj_scroll_by(ui.screen_notification_body, 0, -1*NOTIFICATION_SCROLL_AMOUNT, LV_ANIM_OFF);
//     }

//     if(lv_scr_act() == ui.screen_music){
//       ble_send_command_volume_down();
//     }
//   }

//   lv_task_handler();
// }
// void interface_button_4_cb(uint8_t pin_no, uint8_t button_action){
//   if(button_action ==1){
  
    
//     if(lv_scr_act() == ui.screen_settings ){
//         change_settings_list_focus(-1,  &settings_focus_index, ui.screen_settings_list);
//     }

//     if(lv_scr_act() == ui.screen_ble_settings ){
//         change_settings_list_focus(-1,  &ble_settings_focus_index, ui.screen_ble_settings_list);
//     }

//     if(lv_scr_act() == ui.screen_notification ){
//       lv_obj_scroll_by(ui.screen_notification_body, 0, NOTIFICATION_SCROLL_AMOUNT, LV_ANIM_OFF);
//     }

//     if(lv_scr_act() == ui.screen_music){
//       ble_send_command_volume_up();
//     }
  
//   }

//   lv_task_handler();
// }

// void testing_cb(void * p_event){
//   //lv_obj_scroll_by(ui.screen_settings_list, 0, -10, LV_ANIM_OFF);

// }



// void interface_init(){

  // Init the hardware
//   sharp_mem_helper_init();
    
//   static lv_disp_draw_buf_t  disp_buf;
//   static lv_disp_drv_t disp_drv;
  

//   lv_init();

//   static uint8_t buf[(LCD_HEIGHT ) * (2 + (LCD_WIDTH / 8)) + 2];
//   lv_disp_draw_buf_init(&disp_buf, buf, NULL, LCD_HEIGHT * LCD_WIDTH );

//   lv_disp_drv_init(&disp_drv);
  
//   disp_drv.draw_buf     = &disp_buf;
//   disp_drv.hor_res      = LCD_WIDTH;
//   disp_drv.ver_res      = LCD_HEIGHT;
//   disp_drv.flush_cb     = sharp_mip_flush; // functions from the lvgl sharp_mip driver
//   disp_drv.rounder_cb   = sharp_mip_rounder;
//   disp_drv.set_px_cb    = sharp_mip_set_px;
//   //disp_drv.sw_rotate    = 1;
//   //disp_drv.rotated      = LV_DISP_ROT_90;

//   lv_disp_drv_register(&disp_drv);




  //lv_indev_drv_t buttons_hardware;
  //lv_indev_drv_init(&buttons_hardware);      /*Basic initialization*/
  //buttons_hardware.type =...                 /*See below.*/
  //buttons_hardware.read_cb =...              /*See below.*/
  ///*Register the driver in LVGL and save the created input device object*/
  //lv_indev_t * my_indev = lv_indev_drv_register(&buttons_hardware);



  //// Initialise the screens
//   interface_init_screen_time();
  //interface_init_screen_gif_screen();
//   interface_init_screen_analog_clock();
//   interface_init_screen_music();
//   interface_init_screen_weather();
//   interface_init_screen_settings();
//   interface_init_screen_ble_settings();
//   interface_init_screen_steps();
//   interface_init_screen_qr_code();

//   interface_init_screen_call();
//   interface_init_screen_notification();

//   screen_order[0] = ui.screen_time;
//   screen_order[1] = ui.screen_analog_clock;
//   screen_order[2] = ui.screen_music;
//   screen_order[3] = ui.screen_weather;
//   screen_order[4] = ui.screen_settings;
//   screen_order[5] = ui.screen_steps;
//   screen_order[6] = ui.screen_qr_code;


  
  // Set the starting screen
//   screen_index = 0;
//   lv_scr_load(screen_order[screen_index]);
//   lv_scr_load(ui.screen_time);


//   // simulate a button press every so often
//   ret_code_t err_code = app_timer_create(&timer_id_interface_counter,
//                             APP_TIMER_MODE_REPEATED,
//                             testing_cb );
//   APP_ERROR_CHECK(err_code);
//   APP_ERROR_CHECK(app_timer_start(timer_id_interface_counter, APP_TIMER_TICKS(1000), NULL) );
  

 
//   if(!turn_on) {
//     //uninitdisplay();
//     ASSERT(0);
//   }

// }

#define PIN_SCLK 10
#define PIN_SDI 3
#define PIN_CS  2
#define PIN_DISP 5
#define PIN_BMA_VCC 13
#define PIN_BMP_VCC 15
#define PIN_SW4 30
#define PIN_LED 22
#define PIN_BATT_LEVEL 28
#define PIN_SW2 24
#define PIN_BMA_INT1 23

void display_init(void)
{   
	LOG_INF("Initializeing display");

	char count_str[11] = {0};
	const struct device *display_dev;
	lv_obj_t *hello_world_label;
	lv_obj_t *count_label;

    const struct device *gpio0_dev = DEVICE_DT_GET(DT_NODELABEL(gpio0));
    if (!device_is_ready(gpio0_dev)) {
		LOG_ERR("Device not ready, aborting test");
		return;
	} else {
        LOG_INF("gpio device ready");
    }

    const struct device *gpio1_dev = DEVICE_DT_GET(DT_NODELABEL(gpio1));
    if (!device_is_ready(gpio1_dev)) {
		LOG_ERR("Device not ready, aborting test");
		return;
	} else {
        LOG_INF("gpio device ready");
    }

    gpio_pin_configure(gpio0_dev, PIN_SCLK, GPIO_OUTPUT);
    gpio_pin_configure(gpio0_dev, PIN_SDI, GPIO_OUTPUT);
    gpio_pin_configure(gpio0_dev, PIN_CS, GPIO_OUTPUT);
    gpio_pin_configure(gpio0_dev, PIN_DISP, GPIO_OUTPUT);
    gpio_pin_configure(gpio1_dev, 0, GPIO_OUTPUT); // lcd_disp
    gpio_pin_configure(gpio0_dev, PIN_BMA_VCC, GPIO_OUTPUT);
    gpio_pin_configure(gpio0_dev, PIN_BMP_VCC, GPIO_OUTPUT);
    gpio_pin_configure(gpio0_dev, PIN_SW4, GPIO_OUTPUT);
    gpio_pin_configure(gpio0_dev, 12, GPIO_DISCONNECTED); // sw4
    gpio_pin_configure(gpio0_dev, PIN_LED, GPIO_OUTPUT);
    gpio_pin_configure(gpio0_dev, PIN_BATT_LEVEL, GPIO_OUTPUT);
    gpio_pin_configure(gpio0_dev, 20, GPIO_DISCONNECTED); // PIN_BATT_LEVEL
    gpio_pin_configure(gpio0_dev, PIN_SW2, GPIO_OUTPUT);
    gpio_pin_configure(gpio1_dev, 4, GPIO_DISCONNECTED); // sw2
    gpio_pin_configure(gpio0_dev, PIN_BMA_INT1, GPIO_OUTPUT);
    gpio_pin_configure(gpio1_dev, 10, GPIO_OUTPUT); //bma_int2
    gpio_pin_configure(gpio1_dev, 6, GPIO_DISCONNECTED); // bma_int1
    gpio_pin_configure(gpio1_dev, 7, GPIO_DISCONNECTED); // bma_int2

    
    while(true){
        gpio_pin_toggle(gpio0_dev, PIN_SCLK); //no, n
        gpio_pin_toggle(gpio0_dev, PIN_SDI); //no, n
        gpio_pin_toggle(gpio0_dev, PIN_CS); //no, n
        gpio_pin_toggle(gpio0_dev, PIN_DISP); //no, y
        gpio_pin_toggle(gpio1_dev, 0); 
        gpio_pin_toggle(gpio0_dev, PIN_BMA_VCC); //yes , y
        gpio_pin_toggle(gpio0_dev, PIN_BMP_VCC); //y ,y
        gpio_pin_toggle(gpio0_dev, PIN_SW4); //n, y
        gpio_pin_toggle(gpio0_dev, PIN_LED); //n, n
        gpio_pin_toggle(gpio0_dev, PIN_BATT_LEVEL); //always high, 
        gpio_pin_toggle(gpio0_dev, PIN_SW2);  // no, n
        gpio_pin_toggle(gpio0_dev, PIN_BMA_INT1); // no, yes with both pins output.
        // gpio_pin_toggle(gpio1_dev, 6);
        k_msleep(1500);
    }
	display_dev = DEVICE_DT_GET(DT_CHOSEN(zephyr_display));

	if (!device_is_ready(display_dev)) {
		LOG_ERR("Device not ready, aborting test");
		return;
	} else {
        LOG_INF("Display is ready");
    }

    // gpio_pin_configure(gpio0_dev, 28, GPIO_OUTPUT);
    // gpio_pin_set(gpio0_dev, 28, 0);
    // gpio_pin_configure(gpio0_dev, 29, GPIO_OUTPUT);
    // gpio_pin_set(gpio0_dev, 29, 0);

    // gpio_pin_configure(gpio0_dev, 31, GPIO_OUTPUT);
    // gpio_pin_set(gpio0_dev, 31, 1);
    // gpio_pin_configure(gpio0_dev, 26, GPIO_OUTPUT);
    // gpio_pin_set(gpio0_dev, 26, 1);

    // // EXTMODE
    // gpio_pin_configure(gpio0_dev, 30, GPIO_OUTPUT);
    
    // #if DT_NODE_HAS_PROP(DT_CHOSEN(zephyr_display), extcomin_gpios)
    //     gpio_pin_set(gpio0_dev, 30, 1);
    // #else
    //     gpio_pin_set(gpio0_dev, 30, 0);
    // #endif

    // display_set_orientation(display_dev, DISPLAY_ORIENTATION_ROTATED_180);
    // lv_disp_set_rotation(lv_disp_get_default(), LV_DISP_ROT_180);
    // disp_update_orientation(DISPLAY_ORIENTATION_ROTATED_180);

	// if (IS_ENABLED(CONFIG_LV_Z_POINTER_KSCAN)) {
	// 	lv_obj_t *hello_world_button;

	// 	hello_world_button = lv_btn_create(lv_scr_act());
	// 	lv_obj_align(hello_world_button, LV_ALIGN_CENTER, 0, 0);
	// 	hello_world_label = lv_label_create(hello_world_button);
	// } else {
	// 	hello_world_label = lv_label_create(lv_scr_act());
	// }

	// lv_label_set_text(hello_world_label, "Hello world!");
	// lv_obj_align(hello_world_label, LV_ALIGN_CENTER, 0, 0);

	// count_label = lv_label_create(lv_scr_act());
	// lv_obj_align(count_label, LV_ALIGN_BOTTOM_MID, 0, 0);

	// lv_task_handler();
	// display_blanking_off(display_dev);

    // lv_obj_t * obj = lv_obj_create(lv_scr_act());
    // lv_obj_set_style_bg_color(obj, lv_color_black(), 0);
    // lv_obj_set_style_radius(obj, LV_RADIUS_CIRCLE, 0);

    // lv_obj_align(obj, LV_ALIGN_LEFT_MID, 10, 0);

    // lv_anim_t a;
    // lv_anim_init(&a);
    // lv_anim_set_var(&a, obj);
    // lv_anim_set_values(&a, 10, 50);
    // lv_anim_set_time(&a, 1000);
    // lv_anim_set_playback_delay(&a, 100);
    // lv_anim_set_playback_time(&a, 300);
    // lv_anim_set_repeat_delay(&a, 500);
    // lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
    // lv_anim_set_path_cb(&a, lv_anim_path_ease_in_out);

    // lv_anim_set_exec_cb(&a, anim_size_cb);
    // lv_anim_start(&a);
    // lv_anim_set_exec_cb(&a, anim_x_cb);
    // lv_anim_set_values(&a, 10, 40);
    // lv_anim_start(&a);

	// while (1) {
    //     // LOG_INF("In loop");
	// 	if ((count % 10) == 0U) {
	// 		sprintf(count_str, "%d", count/10);
	// 		lv_label_set_text(count_label, count_str);
	// 	} 
    //     // else if ((count % 4) == 0U) {
    //     //     LOG_INF("Clearning screen");
    //     //     lv_obj_clean(lv_scr_act());
    //     // }
	// 	lv_task_handler();
	// 	++count;
	// 	k_sleep(K_MSEC(20));
	// }

  interface_init_screen_time();
  lv_scr_load(ui.screen_time);
    while (1) {
        if ((count % 10) == 0U) {
            // LOG_INF("In loop");
            sprintf(count_str, "%d", count/10);
            lv_label_set_text(ui.screen_time_hours_mins, count_str);
        } 
        // else if ((count % 4) == 0U) {
        //     LOG_INF("Clearning screen");
        //     lv_obj_clean(lv_scr_act());
        // }
        lv_task_handler();
        ++count;
        k_sleep(K_MSEC(100));
    }
}

// 960105569