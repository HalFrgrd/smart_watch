
#pragma once
#include <stdint.h>
// Interface between gadgetbridge and the watch.


#define GADGETBRIDGE_MESSAGE_MAX_LEN    1024
#define GADGETBRIDGE_START_FLAG         0x10
#define GADGETBRIDGE_END_FLAG           0x0A
#define GADGETBRIDGE_JSON_START         "\x10GB("
#define GADGETBRIDGE_JSON_END           ")\x0A"
#define GADGETBRIDGE_TIME_SET_START     "\x10watch.rtc.set_localtime(("

void parse_gadgetbridge_message( char* data, uint16_t length);
