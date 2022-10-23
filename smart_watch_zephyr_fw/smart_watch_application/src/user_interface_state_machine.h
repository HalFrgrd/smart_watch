#pragma once

typedef enum { 
    S_TIME, 
    S_ANALOG_TIME,
    // s_music,
    // s_weather,
    // s_settings,
    // s_steps,
    // s_qr_code
} ui_state_t;

void state_machine_transition_to_state(ui_state_t new_state);

void user_interface_state_machine_init(void);