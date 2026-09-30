#pragma once

#include <time.h>

void clock_timer_init(void);

void clock_timer_set_timestamp(time_t new_timestamp);

time_t clock_timer_time_since_last_sync();