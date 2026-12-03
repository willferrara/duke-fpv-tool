#ifndef DUKE_FPV_APP_SETTINGS_H
#define DUKE_FPV_APP_SETTINGS_H

#include <stdint.h>
#include <stdbool.h>
#include "../hal/hal.h"
#include "../ui/gfx.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SETTINGS_DEFAULT_CONTRAST   200U
#define SETTINGS_DEFAULT_FLIP       0U
#define SETTINGS_DEFAULT_MUTE       0U
#define SETTINGS_DEFAULT_DIM_IDX    2U /* 60s */

void app_settings_init(void);
void app_settings_enter(void);
void app_settings_tick(uint32_t now_ms, hal_btn_event_t up, hal_btn_event_t down,
                       hal_btn_event_t enter, hal_btn_event_t back);
void app_settings_render(gfx_t *g, uint32_t now_ms);

/* Getters & helpers for OS and tests */
uint8_t app_settings_get_contrast(void);
bool app_settings_is_flipped(void);
bool app_settings_is_muted(void);
uint8_t app_settings_get_dim_idx(void);
uint32_t app_settings_get_dim_ms(void);
void app_settings_reset_defaults(void);

#ifdef __cplusplus
}
#endif

#endif /* DUKE_FPV_APP_SETTINGS_H */
