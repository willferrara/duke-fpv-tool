#ifndef DUKE_FPV_APP_PWM_H
#define DUKE_FPV_APP_PWM_H

#include <stdint.h>
#include <stdbool.h>
#include "../ui/gfx.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PWM_ARM_HOLD_MS 1500U

void app_pwm_init(void);
void app_pwm_enter(void);
void app_pwm_leave(void);
void app_pwm_tick(uint32_t now_ms, hal_btn_event_t up, hal_btn_event_t down,
                  hal_btn_event_t enter, hal_btn_event_t back);
void app_pwm_render(gfx_t *g, uint32_t now_ms);

/* Inspectable for unit tests */
bool app_pwm_is_armed(void);
uint16_t app_pwm_get_us(void);

#ifdef __cplusplus
}
#endif

#endif /* DUKE_FPV_APP_PWM_H */
