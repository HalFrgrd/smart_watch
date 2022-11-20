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


void display_init(void)
{   
	LOG_INF("Initializeing display");

	char count_str[11] = {0};
	const struct device *display_dev;
	lv_obj_t *hello_world_label;
	lv_obj_t *count_label;
	display_dev = DEVICE_DT_GET(DT_CHOSEN(zephyr_display));

    const struct device *gpio0_dev = DEVICE_DT_GET(DT_NODELABEL(gpio0));
    if (!device_is_ready(gpio0_dev)) {
		LOG_ERR("Device not ready, aborting test");
		return;
	} else {
        LOG_INF("gpio device ready");
    }

	if (!device_is_ready(display_dev)) {
		LOG_ERR("Device not ready, aborting test");
		return;
	} else {
        LOG_INF("Display is ready");
    }

    gpio_pin_configure(gpio0_dev, 28, GPIO_OUTPUT);
    gpio_pin_set(gpio0_dev, 28, 0);
    gpio_pin_configure(gpio0_dev, 29, GPIO_OUTPUT);
    gpio_pin_set(gpio0_dev, 29, 0);

    gpio_pin_configure(gpio0_dev, 31, GPIO_OUTPUT);
    gpio_pin_set(gpio0_dev, 31, 1);
    gpio_pin_configure(gpio0_dev, 26, GPIO_OUTPUT);
    gpio_pin_set(gpio0_dev, 26, 1);

    // EXTMODE
    gpio_pin_configure(gpio0_dev, 30, GPIO_OUTPUT);
    
    #if DT_NODE_HAS_PROP(DT_CHOSEN(zephyr_display), extcomin_gpios)
        gpio_pin_set(gpio0_dev, 30, 1);
    #else
        gpio_pin_set(gpio0_dev, 30, 0);
    #endif

    lv_disp_set_rotation(lv_disp_get_default(), LV_DISP_ROT_90);
	if (IS_ENABLED(CONFIG_LV_Z_POINTER_KSCAN)) {
		lv_obj_t *hello_world_button;

		hello_world_button = lv_btn_create(lv_scr_act());
		lv_obj_align(hello_world_button, LV_ALIGN_CENTER, 0, 0);
		hello_world_label = lv_label_create(hello_world_button);
	} else {
		hello_world_label = lv_label_create(lv_scr_act());
	}

	lv_label_set_text(hello_world_label, "Hello world!");
	lv_obj_align(hello_world_label, LV_ALIGN_CENTER, 0, 0);

	count_label = lv_label_create(lv_scr_act());
	lv_obj_align(count_label, LV_ALIGN_BOTTOM_MID, 0, 0);

	lv_task_handler();
	display_blanking_off(display_dev);


    lv_obj_t * obj = lv_obj_create(lv_scr_act());
    lv_obj_set_style_bg_color(obj, lv_color_black(), 0);
    lv_obj_set_style_radius(obj, LV_RADIUS_CIRCLE, 0);

    lv_obj_align(obj, LV_ALIGN_LEFT_MID, 10, 0);

    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, obj);
    lv_anim_set_values(&a, 10, 50);
    lv_anim_set_time(&a, 1000);
    lv_anim_set_playback_delay(&a, 100);
    lv_anim_set_playback_time(&a, 300);
    lv_anim_set_repeat_delay(&a, 500);
    lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_in_out);

    lv_anim_set_exec_cb(&a, anim_size_cb);
    lv_anim_start(&a);
    lv_anim_set_exec_cb(&a, anim_x_cb);
    lv_anim_set_values(&a, 10, 40);
    lv_anim_start(&a);

	while (1) {
        // LOG_INF("In loop");
		if ((count % 10) == 0U) {
			sprintf(count_str, "%d", count/10);
			lv_label_set_text(count_label, count_str);
		} 
        // else if ((count % 4) == 0U) {
        //     LOG_INF("Clearning screen");
        //     lv_obj_clean(lv_scr_act());
        // }
		lv_task_handler();
		++count;
		k_sleep(K_MSEC(20));
	}
}