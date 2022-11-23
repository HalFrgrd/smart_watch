
#include <zephyr/zephyr.h>

#include <zephyr/logging/log.h>
LOG_MODULE_REGISTER(main_app_log);

#include "buttons.h"
#include "clock_timer.h"
#include "user_interface_state_machine.h"
#include "display.h"
#include <zephyr/drivers/hwinfo.h>




void main(void)
{
    LOG_INF("Starting main");

    uint32_t dev_id[4];
    hwinfo_get_device_id((uint8_t *) dev_id, sizeof(dev_id));
    LOG_INF("Device ID: 0x%08x%08x%08x%08x", dev_id[0], dev_id[1], dev_id[2], dev_id[3]);
    // if(dev_id[0] == )

    

    clock_timer_init();
    buttons_init();
    user_interface_state_machine_init();
    display_init();

    while(true){
        k_msleep(20);
    }
}


