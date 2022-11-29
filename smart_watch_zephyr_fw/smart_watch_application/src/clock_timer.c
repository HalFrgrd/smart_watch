#include <zephyr/zephyr.h>
#include "clock_timer.h"
#include "user_interface_app.h"
#include <time.h>

#include <zephyr/logging/log.h>
LOG_MODULE_DECLARE(main_app_log);

static time_t timestamp = 1669486714;
static time_t last_sync_timestamp = 1669486714;

void main_clock_timer_work_handler(struct k_work *work)
{
    timestamp++;
    interface_update_datetime_strings(&timestamp);
}

K_WORK_DEFINE(clock_timer_work, main_clock_timer_work_handler);

void main_clock_timer_handler(struct k_timer *dummy)
{
    k_work_submit(&clock_timer_work);
}

K_TIMER_DEFINE(main_clock_timer, main_clock_timer_handler, NULL);

void clock_timer_init(void){
    k_timer_start(&main_clock_timer, K_SECONDS(1), K_SECONDS(1));
    LOG_INF("Initialized clock timer");
}

void clock_timer_set_timestamp(time_t new_timestamp){
    last_sync_timestamp = new_timestamp;
    timestamp = new_timestamp;
}

time_t clock_timer_time_since_last_sync(){
    return timestamp - last_sync_timestamp;
}