#include <zephyr/zephyr.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/logging/log.h>
LOG_MODULE_DECLARE(main_app_log);
#include <zephyr/data/json.h>


#include <stdio.h>
#include <time.h>

#include "user_interface_app.h"
#include "gadgetbridge.h"

#define MAX_NUMBER_OF_JSON_TOKENS 20




struct delete_notification {
    const char *t;
    int id;
};

struct find {
    const char *t;
    bool n;
};

struct vibrate {
    const char *t;
    int n;
};

struct weather {
    const char *t;
    const char *temp;
    const char *hum;
    const char *txt;
    const char *wind;
    const char *loc;
};

struct musicstate {
    const char *t;
    const char *state;
    int position;
    bool shuffle;
    bool repeat;
};

struct musicinfo {
    const char *t;
    const char *artist;
    const char *album;
    const char *track;
    int dur;
    int c;
    int n;
};

struct call {
    const char *t;
    const char *cmd;
    const char *name;
    const char *number;
};




struct notification {
    const char *t;
    int id;
    const char *src;
    const char *title;
    const char *subject;
    const char *body;
    const char *sender;
    const char *tel;
};

static const struct json_obj_descr notification_description[] = {
	JSON_OBJ_DESCR_PRIM(struct notification, id, JSON_TOK_NUMBER),
	// JSON_OBJ_DESCR_PRIM(struct notification, src, JSON_TOK_STRING),
	JSON_OBJ_DESCR_PRIM(struct notification, subject, JSON_TOK_STRING),
	// JSON_OBJ_DESCR_PRIM(struct notification, title, JSON_TOK_STRING),
	JSON_OBJ_DESCR_PRIM(struct notification, body, JSON_TOK_STRING),
	JSON_OBJ_DESCR_PRIM(struct notification, t, JSON_TOK_STRING),
	JSON_OBJ_DESCR_PRIM(struct notification, sender, JSON_TOK_STRING),
	JSON_OBJ_DESCR_PRIM(struct notification, tel, JSON_TOK_STRING),
};


struct gadget_bridge_json {
    bool repeat;
    bool shuffle;
    const char *album;
    const char *artist;
    const char *body;
    const char *cmd;
    const char *hum;
    const char *loc;
    const char *name;
    const char *number;
    const char *sender;
    const char *src;
    const char *state;
    const char *subject;
    const char *t;
    const char *tel;
    const char *temp;
    const char *title;
    const char *track;
    const char *txt;
    const char *wind;
    int c;
    int dur;
    int id;
    int n;
    int position;
};

static const struct json_obj_descr gadgetbridge_json_description[] = {
    JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, repeat, JSON_TOK_TRUE),
    JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, shuffle, JSON_TOK_TRUE),
    JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, album,    JSON_TOK_STRING),
    JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, artist,    JSON_TOK_STRING),
    JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, body,    JSON_TOK_STRING),
    JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, cmd,    JSON_TOK_STRING),
    JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, hum,    JSON_TOK_STRING),
    JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, loc,    JSON_TOK_STRING),
    JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, name,    JSON_TOK_STRING),
    JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, number,    JSON_TOK_STRING),
    JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, sender,    JSON_TOK_STRING),
    JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, src,    JSON_TOK_STRING),
    JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, state,    JSON_TOK_STRING),
    JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, subject,    JSON_TOK_STRING),
    JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, t,    JSON_TOK_STRING),
    JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, tel,    JSON_TOK_STRING),
    JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, temp,    JSON_TOK_STRING),
    JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, title,    JSON_TOK_STRING),
    JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, track,    JSON_TOK_STRING),
    JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, txt,    JSON_TOK_STRING),
    JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, wind,    JSON_TOK_STRING),
    JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, c,    JSON_TOK_NUMBER),
    JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, dur,    JSON_TOK_NUMBER),
    JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, id,    JSON_TOK_NUMBER),
    JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, n,    JSON_TOK_NUMBER),
    JSON_OBJ_DESCR_PRIM(struct gadget_bridge_json, position,    JSON_TOK_NUMBER),
};




// static void parse_json(gb_command_t *gb_command){

//   int json_err_code = jsmn_parse(&parser, gb_command->json_string_start, gb_command->json_string_length, gb_command->tokens, MAX_NUMBER_OF_JSON_TOKENS);
//   if(json_err_code < 0){
//     NRF_LOG_WARNING("JSON parsing failed.");
//     return;
//   }

//   char * command_type = get_str_value_from_key(gb_command, "t");
  
//   if(strcmp(command_type, "notify-") ==0 ){ // Must check notify- before notify.
//       LOG_DBG("Gadgetbridge command was a notify-");

//   } else if(strcmp(command_type, "notify" ) == 0){
//       LOG_DBG("Gadgetbridge command was a notify");
//       //notif_strings_t *notif_strings_ptr = get_notif_strings();
//       char * src = get_str_value_from_key(gb_command, "src");
//       lv_label_set_text( ui.screen_notification.source , src? src : "unknown");

//       char * title = get_str_value_from_key(gb_command, "title");
//       lv_label_set_text( ui.screen_notification.title  , title ? title: "unknown");

//       char * body = get_str_value_from_key(gb_command, "body");
//       lv_label_set_text( ui.screen_notification.body   , body ? body : "unknown");

//     //   interface_load_notif_screen();

//   } else if(strcmp(command_type, "alarm" ) == 0){
//       LOG_DBG("Gadgetbridge command was a alarm");

//   } else if(strcmp(command_type, "find") == 0){
//       LOG_DBG("Gadgetbridge command was a find");

//   } else if(strcmp(command_type, "vibrate") == 0){
//       LOG_DBG("Gadgetbridge command was a vibrate");

//   } else if(strcmp(command_type, "weather") == 0){
//       LOG_DBG("Gadgetbridge command was a weather");
      

//       int temp = atoi(get_str_value_from_key(gb_command, "temp")) -273;
//       if(temp) lv_label_set_text_fmt( ui.screen_weather.temp   ,"%d°C", temp);

      
//       char * desc = get_str_value_from_key(gb_command, "txt");
//       lv_label_set_text( ui.screen_weather.desc   , desc ? desc : "unknown");


//       int hum = atoi(get_str_value_from_key(gb_command, "hum"));
//       if(hum) lv_label_set_text_fmt( ui.screen_weather.humidity, "%d%", hum);

//       int wind = atoi(get_str_value_from_key(gb_command, "wind"));
//       int wdir = atoi(get_str_value_from_key(gb_command, "wdir"));

//       char wdir_fmt[5];
//       switch(wdir){
//         case 0: strcpy(wdir_fmt,"N"); break;
//         case 45: strcpy(wdir_fmt,"NE"); break;
//         case 90: strcpy(wdir_fmt,"E"); break;
//         case 135: strcpy(wdir_fmt,"SE"); break;
//         case 180: strcpy(wdir_fmt,"S"); break;
//         case 225: strcpy(wdir_fmt,"SW"); break;
//         case 270: strcpy(wdir_fmt,"W"); break;
//         case 315: strcpy(wdir_fmt,"NW"); break;
//         default: strcpy(wdir_fmt,"--"); break;
//       }
//       lv_label_set_text_fmt( ui.screen_weather.wind, "%dkph %s", wind, wdir_fmt);
     

//       char * loc = get_str_value_from_key(gb_command, "loc");
//       lv_label_set_text( ui.screen_weather.loc   , loc ? loc : "unknown");

//       //lv_scr_load(ui.screen_weather);

//   } else if(strcmp(command_type, "musicstate") == 0){
//       LOG_DBG("Gadgetbridge command was a musicstate");

      
//       ui.screen_music.position_val = atoi(get_str_value_from_key(gb_command, "position"));
       
//       music_song_position_cb(NULL);

//       ui.screen_music.state_paused = strcmp(get_str_value_from_key(gb_command, "state"), "pause") ? 0 : 1; //strcmp is weird, returns 0 if both same
      
//       if(ui.screen_music.state_paused){
//           lv_label_set_text(ui.screen_music.state, LV_SYMBOL_PLAY);
//           interface_music_stop_timer();
//       } else{
//           lv_label_set_text(ui.screen_music.state, LV_SYMBOL_PAUSE);
//           interface_music_start_timer();
//       }

//       lv_scr_load(ui.screen_music);

//   } else if(strcmp(command_type, "musicinfo") == 0){
//       LOG_DBG("Gadgetbridge command was a musicinfo");

//       char * artist_name = get_str_value_from_key(gb_command, "artist");
//       char * song_name   = get_str_value_from_key(gb_command, "track");

//       lv_label_set_text( ui.screen_music.artist , strlen(artist_name) > 0 ? artist_name : "unknown" );
//       lv_label_set_text( ui.screen_music.song  , strlen(song_name) > 0 ? song_name : "unknown");
      
//       ui.screen_music.duration_val = atoi(get_str_value_from_key(gb_command, "dur"));
//       lv_label_set_text_fmt(ui.screen_music.duration, "%d:%02d",ui.screen_music.duration_val/60,ui.screen_music.duration_val%60);
      
//   } else if(strcmp(command_type, "call" ) == 0){
//       LOG_DBG("Gadgetbridge command was a call");

//       char * name = get_str_value_from_key(gb_command, "name");
//       lv_label_set_text( ui.screen_call.name, name ? name : "unknown");

//       char * number = get_str_value_from_key(gb_command, "number");
//       lv_label_set_text( ui.screen_call.number, number ? number : "unknown");

//       char * cmd = get_str_value_from_key(gb_command, "cmd");
//       lv_label_set_text( ui.screen_call.cmd, cmd ? cmd : "unknown");
 
//       interface_load_call_screen();

//   } else if(strcmp(command_type, "act" ) == 0){
//       LOG_DBG("Gadgetbridge command was a act");
//   } 
// }




void parse_gadgetbridge_message( char* data, uint16_t data_length){
    //simple_beep();

    if (strncmp(data, GADGETBRIDGE_TIME_SET_START, strlen(GADGETBRIDGE_TIME_SET_START)) == 0){
        LOG_DBG("Gadget bridge message is a set time command");
        struct tm tm;
        LOG_HEXDUMP_DBG(data +strlen(GADGETBRIDGE_TIME_SET_START), 10, "Time string");
        // strptime(data +strlen(GADGETBRIDGE_TIME_SET_START), "%Y, %m, %d, %H, %M, %S", &tm);


        if(sscanf(data +strlen(GADGETBRIDGE_TIME_SET_START), "%d, %d, %d, %d, %d, %d", &tm.tm_year, &tm.tm_mon, &tm.tm_mday, &tm.tm_hour, &tm.tm_min, &tm.tm_sec) != EOF){ 
            LOG_DBG("%d %d %d", tm.tm_hour, tm.tm_min, tm.tm_sec);
            // time_t rawTime;
            // time(&rawTime);
            // parsedTime = localtime(&rawTime);
            // // tm_year is years since 1900
            // parsedTime->tm_year = year - 1900;
            // // tm_months is months since january
            // parsedTime->tm_mon = month - 1;
            // parsedTime->tm_mday = day;
        }


    } else if(data_length > strlen(GADGETBRIDGE_JSON_START) + strlen(GADGETBRIDGE_JSON_END)){
        LOG_DBG("Gadget bridge message is a regular command");

        if(strncmp(data, GADGETBRIDGE_JSON_START, strlen(GADGETBRIDGE_JSON_START)) == 0 ){
            LOG_DBG("Start matches");
        }
        LOG_HEXDUMP_DBG(data + data_length - strlen(GADGETBRIDGE_JSON_END), strlen(GADGETBRIDGE_JSON_END), "End of message: ");
        LOG_HEXDUMP_DBG(GADGETBRIDGE_JSON_END, strlen(GADGETBRIDGE_JSON_END), "GADGETBRIDGE_JSON_END: ");
        if (strncmp(data + data_length - strlen(GADGETBRIDGE_JSON_END), GADGETBRIDGE_JSON_END, strlen(GADGETBRIDGE_JSON_END)) ==0) {
            LOG_DBG("End matches");
        }

        // static gb_command_t gb_command;
        // strncpy(gb_command.data, data, data_length);
        // gb_command.data_length = data_length;
        // gb_command.json_string_start = gb_command.data+4;
        // gb_command.json_string_length = data_length-6;

        // parse_json(&gb_command);

        /* decode a single object */
        struct notification temp_results;

        LOG_HEXDUMP_DBG(data+strlen(GADGETBRIDGE_JSON_START), data_length - strlen(GADGETBRIDGE_JSON_START) - strlen(GADGETBRIDGE_JSON_END), "Json string: " );
        
        int ret = json_obj_parse(data+strlen(GADGETBRIDGE_JSON_START), data_length - strlen(GADGETBRIDGE_JSON_START) - strlen(GADGETBRIDGE_JSON_END),
                notification_description,
                ARRAY_SIZE(notification_description),
                &temp_results);
        
        LOG_DBG("Json parse return value: %d", ret);
        // LOG_HEXDUMP_DBG(temp_results.t, 3, "Type: ");
        if(ret < 0){
            LOG_WRN("JSON parse value was bad");
        } else {

        }

    } else {
        LOG_WRN("Gadget bridge was not recognized");
    }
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