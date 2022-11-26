#include <zephyr/zephyr.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/logging/log.h>
LOG_MODULE_DECLARE(main_app_log);

#include "buttons.h"
#include "user_interface_app.h"

#define SW0_NODE	DT_ALIAS(sw0)
#if !DT_NODE_HAS_STATUS(SW0_NODE, okay)
#error "Unsupported board: sw0 devicetree alias is not defined"
#endif

#define SW1_NODE	DT_ALIAS(sw1)
#if !DT_NODE_HAS_STATUS(SW1_NODE, okay)
#error "Unsupported board: sw0 devicetree alias is not defined"
#endif

#define SW2_NODE	DT_ALIAS(sw2)
#if !DT_NODE_HAS_STATUS(SW2_NODE, okay)
#error "Unsupported board: sw0 devicetree alias is not defined"
#endif

#define SW3_NODE	DT_ALIAS(sw3)
#if !DT_NODE_HAS_STATUS(SW3_NODE, okay)
#error "Unsupported board: sw0 devicetree alias is not defined"
#endif

#define DEBOUNCE_TIMEOUT_MS 50
uint64_t last_button_press_time = 0;

static const struct gpio_dt_spec buttons[4] = {
    GPIO_DT_SPEC_GET_OR(SW0_NODE, gpios,{0}),
    GPIO_DT_SPEC_GET_OR(SW1_NODE, gpios,{0}),
    GPIO_DT_SPEC_GET_OR(SW2_NODE, gpios,{0}),
    GPIO_DT_SPEC_GET_OR(SW3_NODE, gpios,{0}),
};

static struct gpio_callback button_cb_data[4];

void button_pressed_handler(const struct device *dev, struct gpio_callback *cb, uint32_t pins)
{
	LOG_DBG("Button pressed at %" PRIu32, k_cycle_get_32());
    uint64_t now = k_uptime_get();
    if ((now - last_button_press_time) < DEBOUNCE_TIMEOUT_MS)
    {
        LOG_DBG("Bounce detected. Won't process this callback.");
        return;
    }
    last_button_press_time = now;


    if(cb == &button_cb_data[0]){
        LOG_DBG("Callback for button 0");
        ui_button_0_callback();

    } else if (cb == &button_cb_data[1]){
        LOG_DBG("Callback for button 1");
        ui_button_1_callback();

    } else if (cb == &button_cb_data[2]){
        LOG_DBG("Callback for button 2");
        ui_button_2_callback();
        
    } else if (cb == &button_cb_data[3]){
        LOG_DBG("Callback for button 3");
        ui_button_3_callback();
    } else {
        LOG_ERR("Callback was not one of the buttons");
    }
}


void buttons_init(void){   
    LOG_INF("buttons inf");
    LOG_DBG("buttons dbg");
    LOG_ERR("buttons err test %d", 50 );
    LOG_ERR("buttons err");
    int ret;
    for(int button_index = 0; button_index < 4; ++button_index){
        const struct gpio_dt_spec button = buttons[button_index];
        if (!device_is_ready(button.port)) {
            LOG_ERR("Button device %s is not ready", (const char *)button.port->name);
            return;
        }

        ret = gpio_pin_configure_dt(&button, GPIO_INPUT);
        if (ret != 0) {
            LOG_ERR("Error %d: failed to configure %s pin %d", ret, button.port->name, button.pin);
            return;
        }

        ret = gpio_pin_interrupt_configure_dt(&button, GPIO_INT_EDGE_TO_ACTIVE);
        if (ret != 0) {
            LOG_ERR("Error %d: failed to configure interrupt on %s pin %d", ret, button.port->name, button.pin);
            return;
        }

        gpio_init_callback(&button_cb_data[button_index], button_pressed_handler, BIT(button.pin));
        gpio_add_callback(button.port, &button_cb_data[button_index]);
        LOG_DBG("Set up button at %s pin %d", button.port->name, button.pin);
    }
	LOG_DBG("Initialized buttons");
    return;
}
