#include <zephyr/zephyr.h>
#include <zephyr/smf.h>

#include <zephyr/logging/log.h>
LOG_MODULE_DECLARE(main_app_log);

#include "user_interface_state_machine.h"

// Forward declaration of state table
static const struct smf_state ui_states[];

/* User defined object */
struct s_object {
        // This must be first. We reinterpret s_obj as smf_ctx later.
        struct smf_ctx ctx;

        /* Other state specific data add here */
} s_obj;

void state_machine_transition_to_state(ui_state_t new_state){
    smf_set_state(SMF_CTX(&s_obj), &ui_states[new_state]);
};

static void s_time_entry(void *o)
{
    LOG_DBG("State machine entry in s_time");
}
static void s_time_run(void *o)
{
    LOG_DBG("State machine run in s_time");
    // smf_set_state(SMF_CTX(&s_obj), &ui_states[S_ANALOG_TIME]);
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
    // smf_set_state(SMF_CTX(&s_obj), &ui_states[S_TIME]);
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
    [S_TIME] = SMF_CREATE_STATE(s_time_entry, s_time_run, s_time_exit),
    [S_ANALOG_TIME] = SMF_CREATE_STATE(s_analog_time_entry, s_analog_time_run, s_analog_time_exit),
};

void user_interface_state_machine_init(void)
{
    /* Set initial state */
    smf_set_initial(SMF_CTX(&s_obj), &ui_states[S_TIME]);

    /* Run the state machine */
    // This will run the current states run function every time we call smf_run_state
    // int32_t ret;
    // while(1) {
    //     /* State machine terminates if a non-zero value is returned */
    //     ret = smf_run_state(SMF_CTX(&s_obj));
    //     if (ret) {
    //         /* handle return code and terminate state machine */
    //         break;
    //     }
    //     k_msleep(1000);
    // }
    LOG_INF("Initialized user interface state machine");
}


void ui_button_0_callback(void){
    // we can also use ->previous state
    if(SMF_CTX(&s_obj)->current == &ui_states[S_ANALOG_TIME]){
        smf_set_state(SMF_CTX(&s_obj), &ui_states[S_TIME]);
    } else if (SMF_CTX(&s_obj)->current == &ui_states[S_TIME]){
        smf_set_state(SMF_CTX(&s_obj), &ui_states[S_ANALOG_TIME]);
    }
}
void ui_button_1_callback(void){

}
void ui_button_2_callback(void){

}
void ui_button_3_callback(void){
    
}