#ifndef DUKE_FPV_APP_LIPO_H
#define DUKE_FPV_APP_LIPO_H

#include <stdint.h>
#include <stdbool.h>
#include "../ui/gfx.h"

#ifdef __cplusplus
extern "C" {
#endif

#define LIPO_STORAGE_MV 3800

/* Pure LiPo calculation helpers (unit-testable) */
uint8_t lipo_detect_cells(uint32_t pack_mv);
uint32_t lipo_cell_mv(uint32_t pack_mv, uint8_t cells);
int32_t lipo_storage_delta_mv(uint32_t cell_mv);
int lipo_soc_percent(uint32_t cell_mv);
const char *lipo_chem_label(uint32_t cell_mv);
const char *lipo_storage_action(int32_t delta_mv);

/* Live telemetry inspection for tests */
uint32_t app_lipo_get_sag_mv(void);

/* App lifecycle */
void app_lipo_init(void);
void app_lipo_enter(void);
void app_lipo_tick(uint32_t now_ms, hal_btn_event_t up, hal_btn_event_t down,
                   hal_btn_event_t enter, hal_btn_event_t back);
void app_lipo_render(gfx_t *g, uint32_t now_ms);

#ifdef __cplusplus
}
#endif

#endif /* DUKE_FPV_APP_LIPO_H */
