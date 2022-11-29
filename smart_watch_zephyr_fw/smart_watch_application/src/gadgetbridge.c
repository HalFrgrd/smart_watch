#include <zephyr/zephyr.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/logging/log.h>
LOG_MODULE_DECLARE(main_app_log);
#include <zephyr/data/json.h>
#include <zephyr/sys/util.h>
#include <zephyr/sys/timeutil.h>

#include <stdio.h>
#include <time.h>
#include <stdlib.h>

#include "user_interface_app.h"
#include "gadgetbridge.h"
#include "clock_timer.h"

#define MAX_NUMBER_OF_JSON_TOKENS 20

static const struct json_obj_descr gb_notification_description[] = {
	JSON_OBJ_DESCR_PRIM(struct gb_notification_t, id, JSON_TOK_NUMBER),
	JSON_OBJ_DESCR_PRIM(struct gb_notification_t, src, JSON_TOK_STRING),
	JSON_OBJ_DESCR_PRIM(struct gb_notification_t, subject, JSON_TOK_STRING),
	JSON_OBJ_DESCR_PRIM(struct gb_notification_t, title, JSON_TOK_STRING),
	JSON_OBJ_DESCR_PRIM(struct gb_notification_t, body, JSON_TOK_STRING),
	JSON_OBJ_DESCR_PRIM(struct gb_notification_t, sender, JSON_TOK_STRING),
	JSON_OBJ_DESCR_PRIM(struct gb_notification_t, tel, JSON_TOK_STRING),
};
// static void gb_deal_with_notification(struct gb_notification *gb){
//     lv_label_set_text(ui.screen_notification.source, gb->src ? gb->src : "unknown");
//     lv_label_set_text(ui.screen_notification.title, gb->title ? gb->title : "unknown");
//     lv_label_set_text(ui.screen_notification.body, gb->body ? gb->body : "unknown");
//     interface_change_screen_state(S_NOTIFICATION);
// }

// struct gb_message_type {
//     const char *t;
// };
static const struct json_obj_descr gb_message_type_description[] = {
	JSON_OBJ_DESCR_PRIM(struct gb_message_t, t, JSON_TOK_STRING),
};

static const struct json_obj_descr gb_delete_notification_description[] = {
	JSON_OBJ_DESCR_PRIM(struct gb_delete_notification_t, t, JSON_TOK_STRING),
	JSON_OBJ_DESCR_PRIM(struct gb_delete_notification_t, id, JSON_TOK_NUMBER),
};

static const struct json_obj_descr gb_find_description[] = {
	JSON_OBJ_DESCR_PRIM(struct gb_find_t, t, JSON_TOK_STRING),
	JSON_OBJ_DESCR_PRIM(struct gb_find_t, n, JSON_TOK_TRUE),
};

static const struct json_obj_descr gb_vibrate_description[] = {
	JSON_OBJ_DESCR_PRIM(struct gb_vibrate_t, t, JSON_TOK_STRING),
	JSON_OBJ_DESCR_PRIM(struct gb_vibrate_t, n, JSON_TOK_TRUE),
};

static const struct json_obj_descr gb_weather_description[] = {
	JSON_OBJ_DESCR_PRIM(struct gb_weather_t, t, JSON_TOK_STRING),
	JSON_OBJ_DESCR_PRIM(struct gb_weather_t, temp, JSON_TOK_STRING),
	JSON_OBJ_DESCR_PRIM(struct gb_weather_t, hum, JSON_TOK_STRING),
	JSON_OBJ_DESCR_PRIM(struct gb_weather_t, txt, JSON_TOK_STRING),
	JSON_OBJ_DESCR_PRIM(struct gb_weather_t, wind, JSON_TOK_STRING),
	JSON_OBJ_DESCR_PRIM(struct gb_weather_t, loc, JSON_TOK_STRING),
};

static const struct json_obj_descr gb_musicstate_description[] = {
	JSON_OBJ_DESCR_PRIM(struct gb_musicstate_t, t, JSON_TOK_STRING),
	JSON_OBJ_DESCR_PRIM(struct gb_musicstate_t, state, JSON_TOK_STRING),
	JSON_OBJ_DESCR_PRIM(struct gb_musicstate_t, position, JSON_TOK_NUMBER),
	JSON_OBJ_DESCR_PRIM(struct gb_musicstate_t, shuffle, JSON_TOK_TRUE),
	JSON_OBJ_DESCR_PRIM(struct gb_musicstate_t, repeat, JSON_TOK_TRUE),
};

static const struct json_obj_descr gb_musicinfo_description[] = {
	JSON_OBJ_DESCR_PRIM(struct gb_musicinfo_t, t, JSON_TOK_STRING),
	JSON_OBJ_DESCR_PRIM(struct gb_musicinfo_t, artist, JSON_TOK_STRING),
	JSON_OBJ_DESCR_PRIM(struct gb_musicinfo_t, album, JSON_TOK_STRING),
	JSON_OBJ_DESCR_PRIM(struct gb_musicinfo_t, track, JSON_TOK_STRING),
	JSON_OBJ_DESCR_PRIM(struct gb_musicinfo_t, dur, JSON_TOK_NUMBER),
	JSON_OBJ_DESCR_PRIM(struct gb_musicinfo_t, c, JSON_TOK_NUMBER),
	JSON_OBJ_DESCR_PRIM(struct gb_musicinfo_t, n, JSON_TOK_NUMBER),
};

static const struct json_obj_descr gb_call_description[] = {
	JSON_OBJ_DESCR_PRIM(struct gb_call_t, t, JSON_TOK_STRING),
	JSON_OBJ_DESCR_PRIM(struct gb_call_t, cmd, JSON_TOK_STRING),
	JSON_OBJ_DESCR_PRIM(struct gb_call_t, name, JSON_TOK_STRING),
	JSON_OBJ_DESCR_PRIM(struct gb_call_t, number, JSON_TOK_STRING),
};

#define BYTE_TO_BINARY_PATTERN "%c%c%c%c%c%c%c%c"
#define BYTE_TO_BINARY(byte)  \
  (byte & 0x80 ? '1' : '0'), \
  (byte & 0x40 ? '1' : '0'), \
  (byte & 0x20 ? '1' : '0'), \
  (byte & 0x10 ? '1' : '0'), \
  (byte & 0x08 ? '1' : '0'), \
  (byte & 0x04 ? '1' : '0'), \
  (byte & 0x02 ? '1' : '0'), \
  (byte & 0x01 ? '1' : '0') 


// struct gadget_bridge_json {
//     bool repeat;
//     bool shuffle;
//     const char *album;
//     const char *artist;
//     const char *body;
//     const char *cmd;
//     const char *hum;
//     const char *loc;
//     const char *name;
//     const char *number;
//     const char *sender;
//     const char *src;
//     const char *state;
//     const char *subject;
//     const char *t;
//     const char *tel;
//     const char *temp;
//     const char *title;
//     const char *track;
//     const char *txt;
//     const char *wind;
//     int c;
//     int dur;
//     int id;
//     int n;
//     int position;
// };

// static const struct json_obj_descr gadgetbridge_json_description[] = {
//     JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, repeat, JSON_TOK_TRUE),
//     JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, shuffle, JSON_TOK_TRUE),
//     JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, album,    JSON_TOK_STRING),
//     JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, artist,    JSON_TOK_STRING),
//     JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, body,    JSON_TOK_STRING),
//     JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, cmd,    JSON_TOK_STRING),
//     JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, hum,    JSON_TOK_STRING),
//     JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, loc,    JSON_TOK_STRING),
//     JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, name,    JSON_TOK_STRING),
//     JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, number,    JSON_TOK_STRING),
//     JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, sender,    JSON_TOK_STRING),
//     JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, src,    JSON_TOK_STRING),
//     JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, state,    JSON_TOK_STRING),
//     JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, subject,    JSON_TOK_STRING),
//     JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, t,    JSON_TOK_STRING),
//     JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, tel,    JSON_TOK_STRING),
//     JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, temp,    JSON_TOK_STRING),
//     JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, title,    JSON_TOK_STRING),
//     JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, track,    JSON_TOK_STRING),
//     JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, txt,    JSON_TOK_STRING),
//     JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, wind,    JSON_TOK_STRING),
//     JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, c,    JSON_TOK_NUMBER),
//     JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, dur,    JSON_TOK_NUMBER),
//     JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, id,    JSON_TOK_NUMBER),
//     JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, n,    JSON_TOK_NUMBER),
//     JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, position,    JSON_TOK_NUMBER),
// };

// static void gb_command_specific(const char *command_type)
// {

//     if (strcmp(command_type, "notify-") == 0)
//     { // Must check notify- before notify.
//         LOG_DBG("Gadgetbridge command was a notify-");
//     }
//     else if (strcmp(command_type, "notify") == 0)
//     {
        
//         gb_deal_with_notification()
//         //   interface_load_notif_screen();
//     }
//     else if (strcmp(command_type, "alarm") == 0)
//     {
//         LOG_DBG("Gadgetbridge command was a alarm");
//     }
//     else if (strcmp(command_type, "find") == 0)
//     {
//         LOG_DBG("Gadgetbridge command was a find");
//     }
//     else if (strcmp(command_type, "vibrate") == 0)
//     {
//         LOG_DBG("Gadgetbridge command was a vibrate");
//     }
//     else if (strcmp(command_type, "weather") == 0)
//     {
//         LOG_DBG("Gadgetbridge command was a weather");

//         // int temp = atoi(get_str_value_from_key(gb_command, "temp")) - 273;
//         // if (temp)
//         //     lv_label_set_text_fmt(ui.screen_weather.temp, "%d°C", temp);

//         // char *desc = get_str_value_from_key(gb_command, "txt");
//         // lv_label_set_text(ui.screen_weather.desc, desc ? desc : "unknown");

//         // int hum = atoi(get_str_value_from_key(gb_command, "hum"));
//         // if (hum)
//         //     lv_label_set_text_fmt(ui.screen_weather.humidity, "%d%", hum);

//         // int wind = atoi(get_str_value_from_key(gb_command, "wind"));
//         // int wdir = atoi(get_str_value_from_key(gb_command, "wdir"));

//         // char wdir_fmt[5];
//         // switch (wdir)
//         // {
//         // case 0:
//         //     strcpy(wdir_fmt, "N");
//         //     break;
//         // case 45:
//         //     strcpy(wdir_fmt, "NE");
//         //     break;
//         // case 90:
//         //     strcpy(wdir_fmt, "E");
//         //     break;
//         // case 135:
//         //     strcpy(wdir_fmt, "SE");
//         //     break;
//         // case 180:
//         //     strcpy(wdir_fmt, "S");
//         //     break;
//         // case 225:
//         //     strcpy(wdir_fmt, "SW");
//         //     break;
//         // case 270:
//         //     strcpy(wdir_fmt, "W");
//         //     break;
//         // case 315:
//         //     strcpy(wdir_fmt, "NW");
//         //     break;
//         // default:
//         //     strcpy(wdir_fmt, "--");
//         //     break;
//         // }
//         // lv_label_set_text_fmt(ui.screen_weather.wind, "%dkph %s", wind, wdir_fmt);

//         // char *loc = get_str_value_from_key(gb_command, "loc");
//         // lv_label_set_text(ui.screen_weather.loc, loc ? loc : "unknown");

//         // lv_scr_load(ui.screen_weather);
//     }
//     else if (strcmp(command_type, "musicstate") == 0)
//     {
//         LOG_DBG("Gadgetbridge command was a musicstate");

//         // ui.screen_music.position_val = atoi(get_str_value_from_key(gb_command, "position"));

//         // music_song_position_cb(NULL);

//         // ui.screen_music.state_paused = strcmp(get_str_value_from_key(gb_command, "state"), "pause") ? 0 : 1; // strcmp is weird, returns 0 if both same

//         // if (ui.screen_music.state_paused)
//         // {
//         //     lv_label_set_text(ui.screen_music.state, LV_SYMBOL_PLAY);
//         //     interface_music_stop_timer();
//         // }
//         // else
//         // {
//         //     lv_label_set_text(ui.screen_music.state, LV_SYMBOL_PAUSE);
//         //     interface_music_start_timer();
//         // }

//         // lv_scr_load(ui.screen_music);
//     }
//     else if (strcmp(command_type, "musicinfo") == 0)
//     {
//         LOG_DBG("Gadgetbridge command was a musicinfo");

//         // char *artist_name = get_str_value_from_key(gb_command, "artist");
//         // char *song_name = get_str_value_from_key(gb_command, "track");

//         // lv_label_set_text(ui.screen_music.artist, strlen(artist_name) > 0 ? artist_name : "unknown");
//         // lv_label_set_text(ui.screen_music.song, strlen(song_name) > 0 ? song_name : "unknown");

//         // ui.screen_music.duration_val = atoi(get_str_value_from_key(gb_command, "dur"));
//         // lv_label_set_text_fmt(ui.screen_music.duration, "%d:%02d", ui.screen_music.duration_val / 60, ui.screen_music.duration_val % 60);
//     }
//     else if (strcmp(command_type, "call") == 0)
//     {
//         LOG_DBG("Gadgetbridge command was a call");

//         // char *name = get_str_value_from_key(gb_command, "name");
//         // lv_label_set_text(ui.screen_call.name, name ? name : "unknown");

//         // char *number = get_str_value_from_key(gb_command, "number");
//         // lv_label_set_text(ui.screen_call.number, number ? number : "unknown");

//         // char *cmd = get_str_value_from_key(gb_command, "cmd");
//         // lv_label_set_text(ui.screen_call.cmd, cmd ? cmd : "unknown");

//         // interface_load_call_screen();
//     }
//     else if (strcmp(command_type, "act") == 0)
//     {
//         LOG_DBG("Gadgetbridge command was a act");
//     } else{
//         LOG_WRN("Not set up for command type: %s", command_type);
//     }
// }

void parse_gadgetbridge_message(struct k_work *gb_work_work){
    //simple_beep();

    struct gadgetbridge_message_work *gb_work = CONTAINER_OF(gb_work_work, struct gadgetbridge_message_work, work);

    if (strncmp(gb_work->message_buffer, GADGETBRIDGE_TIME_SET_START, strlen(GADGETBRIDGE_TIME_SET_START)) == 0){
        LOG_DBG("Gadget bridge message is a set time command");
        struct tm tm;
        LOG_HEXDUMP_DBG(gb_work->message_buffer + strlen(GADGETBRIDGE_TIME_SET_START), 10, "Time string");
        // // strptime(data +strlen(GADGETBRIDGE_TIME_SET_START), "%Y, %m, %d, %H, %M, %S", &tm);

        if(sscanf(gb_work->message_buffer + strlen(GADGETBRIDGE_TIME_SET_START), "%d, %d, %d, %d, %d, %d", &tm.tm_year, &tm.tm_mon, &tm.tm_mday, &tm.tm_hour, &tm.tm_min, &tm.tm_sec) != EOF){ 
            LOG_DBG("Parsed time: %d %d %d", tm.tm_hour, tm.tm_min, tm.tm_sec);
            
            tm.tm_year -= 1900;
            tm.tm_mon -= 1;
            time_t timestamp = timeutil_timegm(&tm);
            clock_timer_set_timestamp(timestamp);
        }

    } else if(gb_work->message_buffer_length > strlen(GADGETBRIDGE_JSON_START) + strlen(GADGETBRIDGE_JSON_END)){

        if(strncmp(gb_work->message_buffer, GADGETBRIDGE_JSON_START, strlen(GADGETBRIDGE_JSON_START)) == 0 ){
            LOG_DBG("Start matches");
        }
        if (strncmp(gb_work->message_buffer + gb_work->message_buffer_length - strlen(GADGETBRIDGE_JSON_END), GADGETBRIDGE_JSON_END, strlen(GADGETBRIDGE_JSON_END)) ==0) {
            LOG_DBG("End matches");
        }
        LOG_DBG("Gadget bridge message is a regular command");

        const uint16_t json_length = gb_work->message_buffer_length - strlen(GADGETBRIDGE_JSON_START) - strlen(GADGETBRIDGE_JSON_END);
        char * json_string = gb_work->message_buffer +strlen(GADGETBRIDGE_JSON_START);
        LOG_HEXDUMP_DBG(json_string, json_length, "Json string: " );
        
        // Initalize a new gb_message to 0.
        // Json fields are sometimes missing so they won't be assigned a value.
        // With this initialisation, we can check if they are 0.
        static const struct gb_message_t gb_message_empty;
        struct gb_message_t gb_message = gb_message_empty;

        // Initial run to find message type.
        // Json library will modify this string
        char * json_string_temp = malloc( json_length * sizeof(char));
        strncpy(json_string_temp, json_string, json_length);
        int ret = json_obj_parse(json_string_temp,
                json_length,
                gb_message_type_description,
                ARRAY_SIZE(gb_message_type_description),
                &gb_message);
        free(json_string_temp);

        LOG_DBG("Json parse return value: %d", ret);
        if(ret < 0){
            LOG_WRN("Couldn't get message type from json");
        } else {
            LOG_DBG("Type of message: %s", gb_message.t);   

            if (strcmp(gb_message.t, "notify-") == 0)
            { // Must check notify- before notify.
                LOG_DBG("Gadgetbridge command was a notify-");
                ret = json_obj_parse(json_string, json_length, gb_delete_notification_description, ARRAY_SIZE(gb_delete_notification_description), &gb_message.data.gb_delete_notification);
            }
            else if (strcmp(gb_message.t, "notify") == 0)
            {
                ret = json_obj_parse(json_string, json_length, gb_notification_description, ARRAY_SIZE(gb_notification_description), &gb_message.data.gb_notification);
                // gb_message.gb_message_callback = &interface_notification_callback;
                // LOG_HEXDUMP_DBG(gb_message.data.gb_notification.id, 5, "id");
                LOG_HEXDUMP_DBG(gb_message.data.gb_notification.src, 5, "src");
                LOG_HEXDUMP_DBG(gb_message.data.gb_notification.subject, 5, "subject");
                LOG_HEXDUMP_DBG(gb_message.data.gb_notification.title, 5, "title");
                LOG_HEXDUMP_DBG(gb_message.data.gb_notification.body, 5, "body");
                LOG_HEXDUMP_DBG(gb_message.data.gb_notification.sender, 5, "sender");
                LOG_HEXDUMP_DBG(gb_message.data.gb_notification.tel, 5, "tel");
                // interface_notification_callback(&gb_message);
            } 
            
            // else if (strcmp(gb_message.t, "alarm") == 0)
            // {
            //     LOG_DBG("Gadgetbridge command was a alarm");
            //     ret = json_obj_parse(json_string, json_length, notification_description, ARRAY_SIZE(alarm_), &gb_message.data.gb_notification);
            // }
            else if (strcmp(gb_message.t, "find") == 0)
            {
                LOG_DBG("Gadgetbridge command was a find");
                ret = json_obj_parse(json_string, json_length, gb_find_description, ARRAY_SIZE(gb_find_description), &gb_message.data.gb_find);
            }
            else if (strcmp(gb_message.t, "vibrate") == 0)
            {
                LOG_DBG("Gadgetbridge command was a vibrate");
                ret = json_obj_parse(json_string, json_length, gb_vibrate_description, ARRAY_SIZE(gb_vibrate_description), &gb_message.data.gb_vibrate);
            }
            else if (strcmp(gb_message.t, "weather") == 0)
            {
                LOG_DBG("Gadgetbridge command was a weather");
                ret = json_obj_parse(json_string, json_length, gb_weather_description, ARRAY_SIZE(gb_weather_description), &gb_message.data.gb_weather);
                // LOG_HEXDUMP_DBG(gb_message.data.gb_weather.loc, "lo")
            }
            else if (strcmp(gb_message.t, "musicstate") == 0)
            {
                LOG_DBG("Gadgetbridge command was a musicstate");
                ret = json_obj_parse(json_string, json_length, gb_musicstate_description, ARRAY_SIZE(gb_musicstate_description), &gb_message.data.gb_musicstate);
            }
            else if (strcmp(gb_message.t, "musicinfo") == 0)
            {
                LOG_DBG("Gadgetbridge command was a musicinfo");
                ret = json_obj_parse(json_string, json_length, gb_musicinfo_description, ARRAY_SIZE(gb_musicinfo_description), &gb_message.data.gb_musicinfo);
            }
            else if (strcmp(gb_message.t, "call") == 0)
            {
                LOG_DBG("Gadgetbridge command was a call");
                ret = json_obj_parse(json_string, json_length, gb_call_description, ARRAY_SIZE(gb_call_description), &gb_message.data.gb_call); 
                LOG_HEXDUMP_DBG(gb_message.data.gb_call.t, 3, "t");
                LOG_HEXDUMP_DBG(gb_message.data.gb_call.cmd, 3, "command");
                LOG_HEXDUMP_DBG(gb_message.data.gb_call.name, 3, "name");
                LOG_HEXDUMP_DBG(gb_message.data.gb_call.number, 3, "number");
            }
            // else if (strcmp(gb_message.t, "act") == 0)
            // {
            //     LOG_DBG("Gadgetbridge command was a act");
            //     ret = json_obj_parse(json_string, json_length, gb_act, ARRAY_SIZE(notification_description), &gb_message.data.gb_notification);
            // }
            else{
                LOG_WRN("Not set up for command type: %s", gb_message.t);
            }     

            if(ret < 0){
                LOG_WRN("Bad parse for message type: "BYTE_TO_BINARY_PATTERN" "BYTE_TO_BINARY_PATTERN"", BYTE_TO_BINARY(ret >> 8), BYTE_TO_BINARY(ret));
            } else {
                // LOG_DBG("Calling gb_message callback");
                // gb_message.gb_message_callback(&gb_message);
            }

        }

    } else {
        LOG_WRN("Gadget bridge was not recognized");
    }

    free(gb_work->message_buffer);
    free(gb_work);
}

// [00:15:37.836,181] <dbg> main_app_log: nus_receive_cb: Full gadgetbridge message of length 54
// [00:15:37.836,212] <dbg> main_app_log: nus_receive_cb: Gadgetbridge message pieced together: 
//                                        10 77 61 74 63 68 2e 72  74 63 2e 73 65 74 5f 6c |.watch.r tc.set_l
//                                        6f 63 61 6c 74 69 6d 65  28 28 32 30 32 32 2c 20 |ocaltime ((2022, 
//                                        31 31 2c 20 32 36 2c 20  32 31 2c 20 31 37 2c 20 |11, 26,  21, 17, 
//                                        31 32 29 29 0a 0a                                |12))..           
    

// [00:01:03.834,564] <dbg> main_app_log: nus_receive_cb: Full gadgetbridge message of length 81
// [00:01:03.834,564] <dbg> main_app_log: nus_receive_cb: Gadgetbridge message pieced together: 
//                                        10 47 42 28 7b 22 74 22  3a 22 63 61 6c 6c 22 2c |.GB({"t" :"call",
//                                        22 63 6d 64 22 3a 22 61  63 63 65 70 74 22 2c 22 |"cmd":"a ccept","
//                                        6e 61 6d 65 22 3a 22 54  65 73 74 6a 73 6a 73 6a |name":"T estjsjsj
//                                        73 6a 73 77 22 2c 22 6e  75 6d 62 65 72 22 3a 22 |sjsw","n umber":"
//                                        54 65 73 74 6a 73 6a 73  6a 73 6a 73 77 22 7d 29 |Testjsjs jsjsw"})
//                                        0a                                               |.    