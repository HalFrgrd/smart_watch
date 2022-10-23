
#include <zephyr/zephyr.h>

#include <zephyr/logging/log.h>
LOG_MODULE_REGISTER(main_app_log);

#include "buttons.h"
#include "clock_timer.h"
#include "user_interface_state_machine.h"

void main(void)
{

    clock_timer_init();
    buttons_init();
    user_interface_state_machine_init();

}
