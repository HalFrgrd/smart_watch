#include <zephyr/zephyr.h>
#include <zephyr/smf.h>

#include <zephyr/logging/log.h>
LOG_MODULE_DECLARE(main_app_log);

#include "user_interface_state_machine.h"

// Forward declaration of state table
static const struct smf_state ui_states[];

/* User defined object */
struct {
        // This must be first. We reinterpret state_obj as smf_ctx later.
        struct smf_ctx ctx;

        /* Other state specific data add here */
} state_obj;

void state_machine_transition_to_state(ui_state_t new_state){
    smf_set_state(SMF_CTX(&state_obj), &ui_states[new_state]);
}

bool state_machine_is_state(ui_state_t state){
    return SMF_CTX(&state_obj)->current == &ui_states[state];
}

static void s_time_entry(void *o)
{
    LOG_DBG("State machine entry in s_time");
}
static void s_time_run(void *o)
{
    LOG_DBG("State machine run in s_time");
}
static void s_time_exit(void *o)
{
    LOG_DBG("State machine exit in s_time");
}


static void s_analog_time_entry(void *o)
{
    LOG_DBG("State machine entry in s_analog_time");
}
static void s_analog_time_run(void *o)
{
    LOG_DBG("State machine run in s_analog_time");
}
static void s_analog_time_exit(void *o)
{
    LOG_DBG("State machine exit in s_analog_time");
}

/* Populate state table */
// syntax here is intializes only specific entries.
// https://stackoverflow.com/questions/38860046/how-to-initialize-only-few-elements-of-an-array-with-some-values
static const struct smf_state ui_states[] = {
    // Use NULL for when there isn't an entry/run/exit function
    [S_TIME]        = SMF_CREATE_STATE(s_time_entry, s_time_run, s_time_exit),
    [S_ANALOG_TIME] = SMF_CREATE_STATE(s_analog_time_entry, s_analog_time_run, s_analog_time_exit),
    [S_MUSIC]       = SMF_CREATE_STATE(NULL, NULL, NULL),
    [S_WEATHER]     = SMF_CREATE_STATE(NULL, NULL, NULL),
    [S_SETTINGS]    = SMF_CREATE_STATE(NULL, NULL, NULL),
    [S_BLE_SETTINGS]= SMF_CREATE_STATE(NULL, NULL, NULL),
    [S_NOTIFICATION]= SMF_CREATE_STATE(NULL, NULL, NULL),
    [S_STEPS]       = SMF_CREATE_STATE(NULL, NULL, NULL),
    [S_DEBUG]       = SMF_CREATE_STATE(NULL, NULL, NULL),
};

void user_interface_state_machine_init(void)
{
    /* Set initial state */
    smf_set_initial(SMF_CTX(&state_obj), &ui_states[S_SETTINGS]);
    LOG_INF("Initialized user interface state machine");
}
