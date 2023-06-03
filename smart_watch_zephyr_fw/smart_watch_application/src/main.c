
#include <zephyr/zephyr.h>
#include <zephyr/device.h>
#include <zephyr/drivers/hwinfo.h>
#include <zephyr/drivers/gpio.h>

#include <pm/pm.h>  
#include <device.h> 

#include <zephyr/devicetree.h>
#include <zephyr/logging/log.h>
#include <zephyr/logging/log_ctrl.h>
LOG_MODULE_REGISTER(main_app_log);

#include "buttons.h"
#include "clock_timer.h"
#include "user_interface_state_machine.h"
#include "user_interface_app.h"
#include "bluetooth_app.h"
#include "buzzer.h"
#include "battery.h"

int change_gpio_voltage(uint32_t target_voltage)
{
    // This will set it once and to reset, either use a new voltage or `nrfjprog --eraseall` to erase everything.
    int err = 0;
    #if defined(CONFIG_BOARD_MY_SMARTWATCH_ISP2053_NRF5340_CPUAPP)
    
    uint32_t regout = NRF_UICR->VREGHVOUT;
    LOG_INF("REGOUT = 0x%08x", regout);

    // NRF_UICR->EXTSUPPLY = 1;
    
    if ((regout & UICR_VREGHVOUT_VREGHVOUT_Msk)  != target_voltage) {
        LOG_INF("Target voltage not set. Configuring");

        // Set NVMC in write mode:
        NRF_NVMC->CONFIG = NVMC_CONFIG_WEN_Wen << NVMC_CONFIG_WEN_Pos;
        while (NRF_NVMC->CONFIG != NVMC_CONFIG_WEN_Wen << NVMC_CONFIG_WEN_Pos) {
            // Wait...
        }

        // Write the actual UICR Register:
        NRF_UICR->VREGHVOUT = (target_voltage | ~UICR_VREGHVOUT_VREGHVOUT_Msk);
        while (NRF_NVMC->READY == NVMC_READY_READY_Busy) {
            // Wait...
        }

        // Set NVMC back in read mode:
        NRF_NVMC->CONFIG = NVMC_CONFIG_WEN_Ren << NVMC_CONFIG_WEN_Pos;
        while (NRF_NVMC->CONFIG != NVMC_CONFIG_WEN_Ren << NVMC_CONFIG_WEN_Pos) {
            // Wait...
        }
        // Check whether it was set successfully:
        if ((NRF_UICR->VREGHVOUT & UICR_VREGHVOUT_VREGHVOUT_Msk) != target_voltage) {
            err = 0;
        }
        // Reset if success. Config will remain on future reboots.
        if (err == 0) {
            NVIC_SystemReset();
        }
    }

    return err;
    #else
    // implement for other chips
    return err;
    #endif
}    

void main(void)
{
    LOG_INF("Starting main");
    int err = change_gpio_voltage(UICR_VREGHVOUT_VREGHVOUT_3V0);
    if(err){
		LOG_ERR("Failed to set regout voltage");
        return;
    } else {
        LOG_INF("Set regout voltage");
    }
    // int err;
    uint32_t dev_id[4];
    hwinfo_get_device_id((uint8_t *) dev_id, sizeof(dev_id));
    LOG_INF("Device ID: 0x%08x%08x%08x%08x", dev_id[0], dev_id[1], dev_id[2], dev_id[3]);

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


    // Set some pins floating. I use two pins on the microcontroller for easier routing
    gpio_pin_configure(gpio0_dev, 24, GPIO_DISCONNECTED); // sw1
    gpio_pin_configure(gpio0_dev,  8, GPIO_DISCONNECTED); // sw2
    gpio_pin_configure(gpio0_dev, 30, GPIO_DISCONNECTED); // sw3
    gpio_pin_configure(gpio0_dev, 20, GPIO_DISCONNECTED); // batt_level
    gpio_pin_configure(gpio0_dev, 31, GPIO_DISCONNECTED); // bma_int1
    gpio_pin_configure(gpio1_dev,  7, GPIO_DISCONNECTED); // bma_int2
    gpio_pin_configure(gpio0_dev, 22, GPIO_DISCONNECTED); // lcd_sclk
    gpio_pin_configure(gpio1_dev,  0, GPIO_DISCONNECTED); // lcd_sdi

    // LCD pins debug
    // gpio_pin_configure(gpio0_dev,  2, GPIO_OUTPUT); 
    // gpio_pin_configure(gpio0_dev,  3, GPIO_OUTPUT); 
    // gpio_pin_configure(gpio0_dev, 10, GPIO_OUTPUT);
    // while(true){
    //     gpio_pin_toggle(gpio0_dev, 2);
    //     gpio_pin_toggle(gpio0_dev, 3);
    //     gpio_pin_toggle(gpio0_dev,10);
    //     k_msleep(500);
    // }

    clock_timer_init();
    buttons_init();
    user_interface_state_machine_init();
    display_init();
    bluetooth_init();
    
    buzzer_init();
    simple_beep();
    
    battery_init();

    // while(true){
    //     k_msleep(100);
    //     while(LOG_PROCESS());
    // }
}
