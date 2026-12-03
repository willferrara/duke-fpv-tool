#ifndef DUKE_FPV_APP_SNIFFER_H
#define DUKE_FPV_APP_SNIFFER_H

#include <stdint.h>
#include "../ui/gfx.h"

#ifdef __cplusplus
extern "C" {
#endif

const char *sniffer_identify_i2c(uint8_t addr);

void app_sniffer_init(void);
void app_sniffer_enter(void);
void app_sniffer_tick(uint32_t now_ms, hal_btn_event_t up, hal_btn_event_t down,
                      hal_btn_event_t enter, hal_btn_event_t back);
void app_sniffer_render(gfx_t *g, uint32_t now_ms);

#ifdef __cplusplus
}
#endif

#endif /* DUKE_FPV_APP_SNIFFER_H */
