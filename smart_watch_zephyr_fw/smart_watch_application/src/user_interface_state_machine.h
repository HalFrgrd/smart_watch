#pragma once

// The order here doesn't mean anything
// We are just defining the universe of states
typedef enum {
    S_TIME, 
    S_ANALOG_TIME,
    // S_MUSIC,
    // S_WEATHER,
    // S_SETTINGS,
    // S_STEPS,
    // S_QR_CODE
} ui_state_t;

void state_machine_transition_to_state(ui_state_t new_state);

void user_interface_state_machine_init(void);

void ui_button_0_callback(void);
void ui_button_1_callback(void);
void ui_button_2_callback(void);
void ui_button_3_callback(void);