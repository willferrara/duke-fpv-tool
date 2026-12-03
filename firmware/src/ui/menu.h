#ifndef DUKE_FPV_MENU_H
#define DUKE_FPV_MENU_H

#include <stdint.h>
#include "gfx.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    APP_ID_MENU = -1,
    APP_ID_MSP = 0,
    APP_ID_CRSF = 1,
    APP_ID_PWM = 2,
    APP_ID_LIPO = 3,
    APP_ID_SNIFFER = 4,
    APP_ID_COUNT = 5
} app_id_t;

void os_init(void);
void os_tick(uint32_t now_ms);
const gfx_t *os_get_gfx(void);
app_id_t os_get_active_app(void);
void ui_toast_show(const char *msg, uint32_t duration_ms);

#ifdef __cplusplus
}
#endif

#endif /* DUKE_FPV_MENU_H */
