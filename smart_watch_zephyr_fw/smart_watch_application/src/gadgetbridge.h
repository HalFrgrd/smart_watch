
#pragma once
#include <stdint.h>
// Interface between gadgetbridge and the watch.


#define GADGETBRIDGE_MESSAGE_MAX_LEN    1024
#define GADGETBRIDGE_START_FLAG         0x10
#define GADGETBRIDGE_END_FLAG           0x0A
#define GADGETBRIDGE_JSON_START         "\x10GB("
#define GADGETBRIDGE_JSON_END           ")\x0A"
#define GADGETBRIDGE_TIME_SET_START     "\x10watch.rtc.set_localtime(("


struct gadgetbridge_message_work {
    struct k_work work;
    uint16_t message_buffer_length;
    char * message_buffer;
};

struct gb_notification_t {
    int id;
    const char *src;
    const char *title;
    const char *subject;
    const char *body;
    const char *sender;
    const char *tel;
};

struct gb_delete_notification_t {
    const char *t;
    int id;
};

struct gb_find_t {
    const char *t;
    bool n;
};


struct gb_vibrate_t {
    const char *t;
    int n;
};

struct gb_weather_t {
    const char *t;
    const char *temp;
    const char *hum;
    const char *txt;
    const char *wind;
    const char *loc;
};

struct gb_musicstate_t {
    const char *t;
    const char *state;
    int position;
    bool shuffle;
    bool repeat;
};

struct gb_musicinfo_t {
    const char *t;
    const char *artist;
    const char *album;
    const char *track;
    int dur;
    int c;
    int n;
};

struct gb_call_t {
    const char *t;
    const char *cmd;
    const char *name;
    const char *number;
};

struct gb_message_t;
typedef void (*gb_message_callback_t)(struct gb_message_t* p);
struct gb_message_t {
    const char *t;
    gb_message_callback_t gb_message_callback;
    union {
        struct gb_notification_t gb_notification;
        struct gb_delete_notification_t gb_delete_notification;
        struct gb_find_t gb_find;
        struct gb_vibrate_t gb_vibrate;
        struct gb_weather_t gb_weather;
        struct gb_musicstate_t gb_musicstate;
        struct gb_musicinfo_t gb_musicinfo;
        struct gb_call_t gb_call;
    } data;
};


void parse_gadgetbridge_message( struct k_work *gb_work);
