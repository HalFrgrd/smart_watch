#pragma once

// The order here doesn't mean anything
// We are just defining the universe of states
typedef enum {
    S_TIME, 
    S_ANALOG_TIME,
    S_MUSIC,
    S_WEATHER,
    S_SETTINGS,
    S_BLE_SETTINGS,
    S_NOTIFICATION,
    S_STEPS,
    S_QR_CODE,
    S_DEBUG,
} ui_state_t;

void user_interface_state_machine_init(void);

void state_machine_transition_to_state(ui_state_t new_state);
bool state_machine_is_state(ui_state_t state);
