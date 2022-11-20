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
void display_init(void)
{   
	LOG_INF("Initializeing display");

    const struct device *gpio0_dev = DEVICE_DT_GET(DT_NODELABEL(gpio0));
    if (!device_is_ready(gpio0_dev)) {
		LOG_ERR("Device not ready, aborting test");
		return;
	} else {
        LOG_INF("gpio device ready");
    }

    gpio_pin_configure(gpio0_dev, 28, GPIO_OUTPUT);
    gpio_pin_set(gpio0_dev, 28, 0);
    gpio_pin_configure(gpio0_dev, 29, GPIO_OUTPUT);
    gpio_pin_set(gpio0_dev, 29, 0);

    gpio_pin_configure(gpio0_dev, 31, GPIO_OUTPUT);
    gpio_pin_set(gpio0_dev, 31, 1);
    gpio_pin_configure(gpio0_dev, 26, GPIO_OUTPUT);
    gpio_pin_set(gpio0_dev, 26, 1);

    gpio_pin_configure(gpio0_dev, 30, GPIO_OUTPUT);
    gpio_pin_set(gpio0_dev, 30, 1);


	char count_str[11] = {0};
	const struct device *display_dev;
	lv_obj_t *hello_world_label;
	lv_obj_t *count_label;

	display_dev = DEVICE_DT_GET(DT_CHOSEN(zephyr_display));
	if (!device_is_ready(display_dev)) {
		LOG_ERR("Device not ready, aborting test");
		return;
	} else {
        LOG_INF("Display is ready");
    }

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

	while (1) {
		if ((count % 100) == 0U) {
			sprintf(count_str, "%d", count/100U);
			lv_label_set_text(count_label, count_str);
		}
		lv_task_handler();
		++count;
		k_sleep(K_MSEC(10));
	}
}