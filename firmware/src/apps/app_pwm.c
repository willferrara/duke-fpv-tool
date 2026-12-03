#include "app_pwm.h"
#include "../ui/menu.h"

typedef enum {
    PWM_MODE_MANUAL = 0,
    PWM_MODE_SWEEP = 1,
    PWM_MODE_CENTER = 2
} pwm_mode_t;

static bool s_armed;
static bool s_arm_latched;
static uint16_t s_pulse_us;
static uint16_t s_freq_hz;
static pwm_mode_t s_mode;
static int s_sweep_dir;
static uint32_t s_last_sweep_ms;
static uint32_t s_last_wave_ms;
static gfx_wave_t s_pwm_wave;

uint16_t app_pwm_clamp_us(int32_t us) {
    if (us < (int32_t)PWM_MIN_US) {
        return PWM_MIN_US;
    }
    if (us > (int32_t)PWM_MAX_US) {
        return PWM_MAX_US;
    }
    return (uint16_t)us;
}

static void pwm_commit_output(void) {
    s_pulse_us = app_pwm_clamp_us((int32_t)s_pulse_us);
    if (!s_armed) {
        hal_pwm_set_us(PWM_SAFE_US, s_freq_hz, false);
    } else {
        hal_pwm_set_us(s_pulse_us, s_freq_hz, true);
    }
}

void app_pwm_disarm(void) {
    s_armed = false;
    s_pulse_us = PWM_SAFE_US;
    hal_pwm_set_us(PWM_SAFE_US, s_freq_hz, false);
}

void app_pwm_set_target_us(int32_t us) {
    s_pulse_us = app_pwm_clamp_us(us);
    pwm_commit_output();
}

void app_pwm_init(void) {
    s_armed = false;
    s_arm_latched = false;
    s_pulse_us = PWM_SAFE_US;
    s_freq_hz = 50U;
    s_mode = PWM_MODE_MANUAL;
    s_sweep_dir = 10;
    s_last_sweep_ms = 0;
    s_last_wave_ms = 0;
    gfx_wave_init(&s_pwm_wave);
}

void app_pwm_enter(void) {
    s_armed = false;
    s_arm_latched = false;
    s_pulse_us = PWM_SAFE_US;
    s_last_wave_ms = 0;
    gfx_wave_init(&s_pwm_wave);
    gfx_wave_push(&s_pwm_wave, (int32_t)PWM_SAFE_US);
    hal_pwm_set_us(PWM_SAFE_US, s_freq_hz, false);
}

void app_pwm_leave(void) {
    s_arm_latched = false;
    app_pwm_disarm();
}

bool app_pwm_is_armed(void) {
    return s_armed;
}

uint16_t app_pwm_get_us(void) {
    return s_pulse_us;
}

void app_pwm_tick(uint32_t now_ms, hal_btn_event_t up, hal_btn_event_t down,
                  hal_btn_event_t enter, hal_btn_event_t back) {
    uint32_t held = hal_btn_held_ms(HAL_BTN_ENTER);

    if (back == HAL_EVT_PRESS) {
        s_arm_latched = false;
        app_pwm_disarm();
        return;
    }

    if (!hal_btn_is_down(HAL_BTN_ENTER)) {
        s_arm_latched = false;
    }

    /* Mandatory 1.5s hold-ENTER arming safety gate */
    if (!s_armed) {
        if (held >= PWM_ARM_HOLD_MS && !s_arm_latched) {
            s_armed = true;
            s_arm_latched = true;
            s_pulse_us = (s_mode == PWM_MODE_CENTER) ? PWM_CENTER_US : PWM_SAFE_US;
            hal_buzzer_tone(2400, 120);
            ui_toast_show("ARMED", 1000);
            pwm_commit_output();
            return;
        } else if (up == HAL_EVT_PRESS) {
            s_freq_hz = (s_freq_hz == 50U) ? 300U : 50U;
        } else if (down == HAL_EVT_PRESS) {
            s_mode = (pwm_mode_t)((s_mode + 1) % 3);
            if (s_mode == PWM_MODE_CENTER) {
                s_pulse_us = PWM_CENTER_US;
            }
        }
        hal_pwm_set_us(PWM_SAFE_US, s_freq_hz, false);
        return;
    }

    /* Armed state: hold-ENTER to toggle back to SAFE/DISARMED */
    if (held >= PWM_DISARM_HOLD_MS && !s_arm_latched) {
        s_arm_latched = true;
        app_pwm_disarm();
        hal_buzzer_tone(1000, 100);
        ui_toast_show("SAFE/DISARMED", 900);
        return;
    }

    if (enter == HAL_EVT_PRESS) {
        /* Cycle mode: MANUAL -> SWEEP -> CENTER (instant 1500us lock) */
        s_mode = (pwm_mode_t)((s_mode + 1) % 3);
        if (s_mode == PWM_MODE_CENTER) {
            s_pulse_us = PWM_CENTER_US;
            ui_toast_show("CENTER 1500us", 700);
        }
    }

    if (s_mode == PWM_MODE_MANUAL) {
        if (up == HAL_EVT_PRESS) {
            s_pulse_us = app_pwm_clamp_us((int32_t)s_pulse_us + 25);
        }
        if (down == HAL_EVT_PRESS) {
            s_pulse_us = app_pwm_clamp_us((int32_t)s_pulse_us - 25);
        }
    } else if (s_mode == PWM_MODE_SWEEP) {
        if ((now_ms - s_last_sweep_ms) >= 30U) {
            int32_t next_us = (int32_t)s_pulse_us + s_sweep_dir;
            s_last_sweep_ms = now_ms;
            if (next_us >= 2000) { next_us = 2000; s_sweep_dir = -10; }
            if (next_us <= 1000) { next_us = 1000; s_sweep_dir = 10; }
            s_pulse_us = app_pwm_clamp_us(next_us);
        }
    } else {
        s_pulse_us = PWM_CENTER_US;
    }

    if ((now_ms - s_last_wave_ms) >= 30U || s_last_wave_ms == 0U) {
        s_last_wave_ms = now_ms;
        gfx_wave_push(&s_pwm_wave, (int32_t)s_pulse_us);
    }

    pwm_commit_output();
}

void app_pwm_render(gfx_t *g, uint32_t now_ms) {
    static const char *kModeStr[3] = {"MAN", "SWP", "CTR"};
    (void)now_ms;

    if (!s_armed) {
        uint32_t held = hal_btn_held_ms(HAL_BTN_ENTER);
        int pct = (int)((held * 100U) / PWM_ARM_HOLD_MS);
        if (pct > 100) pct = 100;

        gfx_draw_badge(g, 2, 11, "SAFE/DISARMED", false);
        gfx_printf(g, 92, 12, "%3uHz", (unsigned)s_freq_hz);
        gfx_printf(g, 2, 23, "MODE:%s CLAMP 900-2100", kModeStr[s_mode]);
        gfx_draw_str(g, 2, 34, "HOLD ENTER 1.5s TO ARM");
        gfx_progress_bar_ticks(g, 2, 44, 124, 9, pct, 4);
        gfx_draw_context_strip(g, "UP:HZ DN:MD", "HLD:ARM");
    } else {
        gfx_printf_inv(g, 2, 11, " ARMED %s %3uHz %4u ",
                       kModeStr[s_mode], (unsigned)s_freq_hz, (unsigned)s_pulse_us);
        gfx_wave_draw(g, &s_pwm_wave, 2, 21, 124, 32, (int32_t)PWM_MIN_US, (int32_t)PWM_MAX_US, false, "u");
        gfx_draw_context_strip(g, "U/D:US HLD:DIS", "BK:SAFE");
    }
}
