#ifndef DUKE_FPV_APP_CRSF_H
#define DUKE_FPV_APP_CRSF_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "../ui/gfx.h"

#ifdef __cplusplus
extern "C" {
#endif

#define CRSF_SYNC_BYTE              0xC8
#define CRSF_FRAMETYPE_LINK_STATS   0x14
#define CRSF_FRAMETYPE_RC_CHANNELS  0x16
#define CRSF_MAX_FRAME_LEN          64

typedef struct {
    uint8_t type;
    uint8_t payload_len;
    uint8_t payload[CRSF_MAX_FRAME_LEN];
} crsf_frame_t;

typedef struct {
    uint8_t buf[CRSF_MAX_FRAME_LEN];
    uint8_t pos;
    uint8_t expected_len;
} crsf_parser_t;

typedef struct {
    int8_t  rssi_dbm;
    uint8_t lq_pct;
    int8_t  snr_db;
    uint8_t rf_mode;
    uint16_t pkt_rate_hz;
    uint8_t tx_pwr_idx;
} crsf_link_stats_t;

/* Pure protocol helpers (unit-testable) */
uint8_t crsf_crc8(const uint8_t *data, size_t len);
void crsf_parser_init(crsf_parser_t *p);
bool crsf_parse_byte(crsf_parser_t *p, uint8_t b, crsf_frame_t *out);
void crsf_unpack_channels(const uint8_t payload[22], uint16_t ch_us[16]);
void crsf_pack_channels(const uint16_t ch_us[16], uint8_t payload[22]);

/* App lifecycle */
void app_crsf_init(void);
void app_crsf_enter(void);
void app_crsf_tick(uint32_t now_ms, hal_btn_event_t up, hal_btn_event_t down,
                   hal_btn_event_t enter, hal_btn_event_t back);
void app_crsf_render(gfx_t *g, uint32_t now_ms);

#ifdef __cplusplus
}
#endif

#endif /* DUKE_FPV_APP_CRSF_H */
