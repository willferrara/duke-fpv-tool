#ifndef DUKE_FPV_MENU_H
#define DUKE_FPV_MENU_H

#include <stdint.h>
#include "gfx.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    APP_ID_MENU = -1,
    APP_ID_TRIAGE = 0,
    APP_ID_MSP = 1,
    APP_ID_CRSF = 2,
    APP_ID_PWM = 3,
    APP_ID_LIPO = 4,
    APP_ID_SNIFFER = 5,
    APP_ID_SETTINGS = 6,
    APP_ID_COUNT = 7
} app_id_t;

typedef void (*ui_modal_cb_t)(bool confirmed);

void os_init(void);
void os_tick(uint32_t now_ms);
const gfx_t *os_get_gfx(void);
app_id_t os_get_active_app(void);
bool os_is_booting(void);
bool os_is_dimmed(void);
void ui_toast_show(const char *msg, uint32_t duration_ms);
void ui_modal_open(const char *title, const char *msg, ui_modal_cb_t cb);
bool ui_modal_is_open(void);

#ifdef __cplusplus
}
#endif

#endif /* DUKE_FPV_MENU_H */
