
#include <zephyr/zephyr.h>

#include <zephyr/logging/log.h>
LOG_MODULE_REGISTER(main_app_log);

#include "buttons.h"
#include "clock_timer.h"
#include "user_interface_state_machine.h"
#include "display.h"

void main(void)
{
    LOG_INF("Starting main");
    clock_timer_init();
    buttons_init();
    user_interface_state_machine_init();
    display_init();

    while(true){
        k_msleep(20);
    }
}
