#ifndef DUKE_FPV_APP_MSP_H
#define DUKE_FPV_APP_MSP_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "../ui/gfx.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Standard Betaflight / INAV MSP v1 command IDs */
#define MSP_CMD_REBOOT          68
#define MSP_CMD_VTX_CONFIG      88
#define MSP_CMD_SET_VTX_CONFIG  89
#define MSP_CMD_ATTITUDE        108
#define MSP_CMD_PID             112
#define MSP_CMD_SET_PID         202
#define MSP_CMD_EEPROM_WRITE    250

#define MSP_MAX_PAYLOAD         64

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
