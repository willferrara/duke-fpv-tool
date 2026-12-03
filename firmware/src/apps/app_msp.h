#ifndef DUKE_FPV_APP_MSP_H
#define DUKE_FPV_APP_MSP_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "../ui/gfx.h"
#include "../profiles/msp_crsf_defs.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint8_t cmd;
    uint8_t size;
    uint8_t dir; /* '<' request, '>' response */
    uint8_t payload[MSP_MAX_PAYLOAD];
} msp_frame_t;

typedef struct {
    uint8_t state;
    uint8_t dir;
    uint8_t size;
    uint8_t cmd;
    uint8_t crc;
    uint8_t idx;
    uint8_t payload[MSP_MAX_PAYLOAD];
} msp_parser_t;

/* Pure protocol helpers (unit-testable) */
size_t msp_encode_v1(uint8_t *out, size_t out_cap, uint8_t dir, uint8_t cmd,
                     const uint8_t *payload, uint8_t size);
void msp_parser_init(msp_parser_t *p);
bool msp_parse_byte(msp_parser_t *p, uint8_t b, msp_frame_t *out);

/* Preset & PID inspection helpers (v0.4) */
bool app_msp_apply_preset(size_t preset_idx);
uint8_t app_msp_get_preset_idx(void);
void app_msp_get_pid(uint8_t out_pid[9]);

/* App lifecycle */
void app_msp_init(void);
void app_msp_enter(void);
void app_msp_tick(uint32_t now_ms, hal_btn_event_t up, hal_btn_event_t down,
                  hal_btn_event_t enter, hal_btn_event_t back);
void app_msp_render(gfx_t *g, uint32_t now_ms);

#ifdef __cplusplus
}
#endif

#endif /* DUKE_FPV_APP_MSP_H */
