#include <zephyr/zephyr.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/logging/log.h>
LOG_MODULE_DECLARE(main_app_log);
#include <zephyr/drivers/pwm.h>

#include "buzzer.h"
#include "user_interface_app.h"

#define MY_PWM_NODE_ID DT_ALIAS(pwmbuzzer)

#if DT_NODE_HAS_STATUS(MY_PWM_NODE_ID, okay)
static const struct pwm_dt_spec pwm_led0 = PWM_DT_SPEC_GET(MY_PWM_NODE_ID);
#else
#error "Choose a supported PWM driver"
#endif


// Time in microseconds
#define FREQ_500HZ 2000L
#define FREQ_1KHZ 1000L
#define FREQ_2KHZ 500L
#define FREQ_4KHZ 250L
#define FREQ_10KHZ 100L

// APP_TIMER_DEF(buzzer_timeout_timer_id);

K_MUTEX_DEFINE(beeping_mutex);
// static uint64_t cycles;

void buzzer_beep(int period_us, int duration_ms)
{
    if (!ui.screen_settings.silenced_state)
    {
        k_mutex_lock(&beeping_mutex, K_FOREVER);

        if (pwm_set_dt(&pwm_led0, PWM_USEC(period_us), PWM_USEC(period_us / 2U)))
        {
            LOG_ERR("pwm pin set fails");
            return;
        }
        k_msleep(duration_ms);
        // turn it off
        if (pwm_set_dt(&pwm_led0, PWM_USEC(period_us), PWM_USEC(0)))
        {
            LOG_ERR("pwm off fails");
            return;
        }

        k_mutex_unlock(&beeping_mutex);
    }
    else
    {
        LOG_DBG("Buzzer not started since already beeping or in silent mode.");
    }
}

// typedef struct note_duration
// {
//     int note;
//     int duration;
// } note_duration;

// void buzzer_play_tune(note_duration tune[]) {
//    int number_of_notes = sizeof(tune)/sizeof(tune[0]);

//   for(int i = 0; i < number_of_notes; i++){
//      note_duration x = tune[i];
//      buzzer_beep(x.note,x.duration);
//      k_msleep(x.duration+5);
//   }
//}

// void play_note_and_wait(int note, int duration_ms)
// {
//     buzzer_beep(note + 1000, duration_ms);
//     k_msleep(duration_ms + 5);
// }

// static const int c = 261;
// static const int d = 294;
// static const int e = 329;
// static const int f = 349;
// static const int g = 391;
// static const int gS = 415;
// static const int a = 440;
// static const int aS = 455;
// static const int b = 466;
// static const int cH = 523;
// static const int cSH = 554;
// static const int dH = 587;
// static const int dSH = 622;
// static const int eH = 659;
// static const int fH = 698;
// static const int fSH = 740;
// static const int gH = 784;
// static const int gSH = 830;
// static const int aH = 880;

// void firstSection()
// {
//     play_note_and_wait(a, 500);
//     play_note_and_wait(a, 500);
//     play_note_and_wait(a, 500);
//     play_note_and_wait(f, 350);
//     play_note_and_wait(cH, 150);
//     play_note_and_wait(a, 500);
//     play_note_and_wait(f, 350);
//     play_note_and_wait(cH, 150);
//     play_note_and_wait(a, 650);

//     k_msleep(500);

//     play_note_and_wait(eH, 500);
//     play_note_and_wait(eH, 500);
//     play_note_and_wait(eH, 500);
//     play_note_and_wait(fH, 350);
//     play_note_and_wait(cH, 150);
//     play_note_and_wait(gS, 500);
//     play_note_and_wait(f, 350);
//     play_note_and_wait(cH, 150);
//     play_note_and_wait(a, 650);

//     k_msleep(500);
// }

// void secondSection()
// {
//     play_note_and_wait(aH, 500);
//     play_note_and_wait(a, 300);
//     play_note_and_wait(a, 150);
//     play_note_and_wait(aH, 500);
//     play_note_and_wait(gSH, 325);
//     play_note_and_wait(gH, 175);
//     play_note_and_wait(fSH, 125);
//     play_note_and_wait(fH, 125);
//     play_note_and_wait(fSH, 250);

//     k_msleep(325);

//     play_note_and_wait(aS, 250);
//     play_note_and_wait(dSH, 500);
//     play_note_and_wait(dH, 325);
//     play_note_and_wait(cSH, 175);
//     play_note_and_wait(cH, 125);
//     play_note_and_wait(b, 125);
//     play_note_and_wait(cH, 250);

//     k_msleep(350);
// }

// void buzzer_play_starwars()
// {

//     // Play first section
//     firstSection();

//     // Play second section
//     secondSection();

//     // Variant 1
//     play_note_and_wait(f, 250);
//     play_note_and_wait(gS, 500);
//     play_note_and_wait(f, 350);
//     play_note_and_wait(a, 125);
//     play_note_and_wait(cH, 500);
//     play_note_and_wait(a, 375);
//     play_note_and_wait(cH, 125);
//     play_note_and_wait(eH, 650);

//     k_msleep(500);

//     // Repeat second section
//     secondSection();

//     // Variant 2
//     play_note_and_wait(f, 250);
//     play_note_and_wait(gS, 500);
//     play_note_and_wait(f, 375);
//     play_note_and_wait(cH, 125);
//     play_note_and_wait(a, 500);
//     play_note_and_wait(f, 375);
//     play_note_and_wait(cH, 125);
//     play_note_and_wait(a, 650);

//     k_msleep(650);
// }

void buzzer_init()
{
    if (!device_is_ready(pwm_led0.dev)) {
		LOG_ERR("Error: PWM device %s is not ready", pwm_led0.dev->name);
		return;
	}
}

void simple_beep()
{
    buzzer_beep(FREQ_2KHZ, 300);
}