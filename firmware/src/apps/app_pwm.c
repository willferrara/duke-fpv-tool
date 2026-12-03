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

void app_pwm_init(void) {
    s_armed = false;
    s_arm_latched = false;
    s_pulse_us = 1000U;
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
    s_pulse_us = 1000U;
    s_last_wave_ms = 0;
    gfx_wave_init(&s_pwm_wave);
    gfx_wave_push(&s_pwm_wave, 1000);
    hal_pwm_set_us(1000U, s_freq_hz, false);
}

void app_pwm_leave(void) {
    s_armed = false;
    s_arm_latched = false;
    hal_pwm_set_us(1000U, s_freq_hz, false);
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

    (void)back;

    if (!hal_btn_is_down(HAL_BTN_ENTER)) {
        s_arm_latched = false;
    }

    /* Mandatory 1.5s hold-ENTER arming safety gate */
    if (!s_armed) {
        if (held >= PWM_ARM_HOLD_MS && !s_arm_latched) {
            s_armed = true;
            s_arm_latched = true;
            s_pulse_us = (s_mode == PWM_MODE_CENTER) ? 1500U : 1000U;
            hal_buzzer_tone(2400, 120);
            ui_toast_show("ARMED", 1000);
        } else if (up == HAL_EVT_PRESS) {
            s_freq_hz = (s_freq_hz == 50U) ? 300U : 50U;
        } else if (down == HAL_EVT_PRESS) {
            s_mode = (pwm_mode_t)((s_mode + 1) % 3);
            if (s_mode == PWM_MODE_CENTER) {
                s_pulse_us = 1500U;
            }
        }
        hal_pwm_set_us(s_pulse_us, s_freq_hz, false);
        return;
    }

    /* Armed state */
    if (held >= 600U && !s_arm_latched) {
        s_armed = false;
        s_arm_latched = true;
        s_pulse_us = 1000U;
        hal_pwm_set_us(1000U, s_freq_hz, false);
        hal_buzzer_tone(1000, 100);
        ui_toast_show("DISARMED", 800);
        return;
    }

    if (enter == HAL_EVT_PRESS) {
        /* Cycle mode: MANUAL -> SWEEP -> CENTER (instant 1500us lock) */
        s_mode = (pwm_mode_t)((s_mode + 1) % 3);
        if (s_mode == PWM_MODE_CENTER) {
            s_pulse_us = 1500U;
            ui_toast_show("CENTER 1500us", 700);
        }
    }

    if (s_mode == PWM_MODE_MANUAL) {
        if (up == HAL_EVT_PRESS) {
            if (s_pulse_us + 25U <= 2000U) s_pulse_us = (uint16_t)(s_pulse_us + 25U);
            else s_pulse_us = 2000U;
        }
        if (down == HAL_EVT_PRESS) {
            if (s_pulse_us >= 1025U) s_pulse_us = (uint16_t)(s_pulse_us - 25U);
            else s_pulse_us = 1000U;
        }
    } else if (s_mode == PWM_MODE_SWEEP) {
        if ((now_ms - s_last_sweep_ms) >= 30U) {
            int next_us = (int)s_pulse_us + s_sweep_dir;
            s_last_sweep_ms = now_ms;
            if (next_us >= 2000) { next_us = 2000; s_sweep_dir = -10; }
            if (next_us <= 1000) { next_us = 1000; s_sweep_dir = 10; }
            s_pulse_us = (uint16_t)next_us;
        }
    } else {
        s_pulse_us = 1500U;
    }

    if ((now_ms - s_last_wave_ms) >= 30U || s_last_wave_ms == 0U) {
        s_last_wave_ms = now_ms;
        gfx_wave_push(&s_pwm_wave, (int32_t)s_pulse_us);
    }

    hal_pwm_set_us(s_pulse_us, s_freq_hz, true);
}

void app_pwm_render(gfx_t *g, uint32_t now_ms) {
    static const char *kModeStr[3] = {"MAN", "SWP", "CTR"};
    (void)now_ms;

    if (!s_armed) {
        uint32_t held = hal_btn_held_ms(HAL_BTN_ENTER);
        int pct = (int)((held * 100U) / PWM_ARM_HOLD_MS);
        if (pct > 100) pct = 100;

        gfx_printf(g, 2, 12, "PWM [SAFE]  %3uHz", (unsigned)s_freq_hz);
        gfx_printf(g, 2, 23, "MODE:%s  PROPS OFF!", kModeStr[s_mode]);
        gfx_draw_str(g, 2, 35, "HOLD ENTER 1.5s TO ARM");
        gfx_progress_bar(g, 2, 46, 124, 10, pct);
    } else {
        gfx_printf_inv(g, 2, 11, " ARMED %s %3uHz %4u ",
                       kModeStr[s_mode], (unsigned)s_freq_hz, (unsigned)s_pulse_us);
        gfx_wave_draw(g, &s_pwm_wave, 2, 22, 124, 31, 1000, 2000, false, "u");
        gfx_draw_str(g, 2, 56, "UP/DN:US ENT:MD BK:OFF");
    }
}
