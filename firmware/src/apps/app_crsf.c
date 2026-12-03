#include "app_crsf.h"
#include <string.h>

uint8_t crsf_crc8(const uint8_t *data, size_t len) {
    uint8_t crc = 0;
    size_t i;
    for (i = 0; i < len; i++) {
        int bit;
        crc ^= data[i];
        for (bit = 0; bit < 8; bit++) {
            if (crc & 0x80U) {
                crc = (uint8_t)((crc << 1) ^ 0xD5U);
            } else {
                crc <<= 1;
            }
        }
    }
    return crc;
}

void crsf_parser_init(crsf_parser_t *p) {
    memset(p, 0, sizeof(*p));
}

bool crsf_parse_byte(crsf_parser_t *p, uint8_t b, crsf_frame_t *out) {
    if (p->pos == 0U) {
        if (b == CRSF_SYNC_BYTE || b == 0xEEU || b == 0xEAU) {
            p->buf[p->pos++] = b;
        }
        return false;
    }
    if (p->pos == 1U) {
        if (b < 2U || b > (CRSF_MAX_FRAME_LEN - 2U)) {
            p->pos = 0U;
            return false;
        }
        p->expected_len = (uint8_t)(b + 2U);
        p->buf[p->pos++] = b;
        return false;
    }

    p->buf[p->pos++] = b;
    if (p->pos >= p->expected_len) {
        uint8_t frame_len = p->buf[1];
        uint8_t calc_crc = crsf_crc8(&p->buf[2], (size_t)(frame_len - 1U));
        uint8_t rx_crc = p->buf[p->expected_len - 1U];
        p->pos = 0U;
        if (calc_crc == rx_crc && out != NULL) {
            out->type = p->buf[2];
            out->payload_len = (uint8_t)(frame_len - 2U);
            if (out->payload_len > 0U) {
                memcpy(out->payload, &p->buf[3], out->payload_len);
            }
            return true;
        }
    }
    return false;
}

static uint16_t crsf_ticks_to_us(uint16_t ticks) {
    /* 172 -> 988us, 992 -> 1500us, 1811 -> 2012us; clamp to 1000..2000 */
    int32_t us = 1500 + (((int32_t)ticks - 992) * 500) / 820;
    if (us < 1000) us = 1000;
    if (us > 2000) us = 2000;
    return (uint16_t)us;
}

static uint16_t crsf_us_to_ticks(uint16_t us) {
    int32_t ticks = 992 + (((int32_t)us - 1500) * 820) / 500;
    if (ticks < 172) ticks = 172;
    if (ticks > 1811) ticks = 1811;
    return (uint16_t)ticks;
}

void crsf_unpack_channels(const uint8_t payload[22], uint16_t ch_us[16]) {
    int ch;
    for (ch = 0; ch < 16; ch++) {
        int bit_idx = ch * 11;
        int byte_idx = bit_idx / 8;
        int bit_off = bit_idx % 8;
        uint32_t v = (uint32_t)payload[byte_idx]
                   | ((uint32_t)payload[byte_idx + 1] << 8);
        if (byte_idx + 2 < 22) {
            v |= ((uint32_t)payload[byte_idx + 2] << 16);
        }
        uint16_t raw = (uint16_t)((v >> bit_off) & 0x7FFU);
        ch_us[ch] = crsf_ticks_to_us(raw);
    }
}

void crsf_pack_channels(const uint16_t ch_us[16], uint8_t payload[22]) {
    int ch;
    memset(payload, 0, 22U);
    for (ch = 0; ch < 16; ch++) {
        uint32_t raw = (uint32_t)(crsf_us_to_ticks(ch_us[ch]) & 0x7FFU);
        int bit_idx = ch * 11;
        int byte_idx = bit_idx / 8;
        int bit_off = bit_idx % 8;
        payload[byte_idx] |= (uint8_t)(raw << bit_off);
        payload[byte_idx + 1] |= (uint8_t)(raw >> (8 - bit_off));
        if (byte_idx + 2 < 22 && bit_off > 5) {
            payload[byte_idx + 2] |= (uint8_t)(raw >> (16 - bit_off));
        }
    }
}

/* ==================== CRSF App State ==================== */
static crsf_parser_t s_crsf;
static uint16_t s_ch[16];
static crsf_link_stats_t s_link;
static int s_page; /* 0: DUAL STICKS, 1: CH1-8, 2: CH9-16, 3: LINK STATS */
static uint32_t s_pkts;

static uint16_t rf_mode_to_hz(uint8_t mode) {
    static const uint16_t kRates[8] = {4, 50, 150, 250, 500, 1000, 333, 100};
    return (mode < 8U) ? kRates[mode] : 250U;
}

void app_crsf_init(void) {
    int i;
    crsf_parser_init(&s_crsf);
    for (i = 0; i < 16; i++) s_ch[i] = 1500U;
    s_ch[2] = 1000U; /* Throttle low */
    memset(&s_link, 0, sizeof(s_link));
    s_link.rssi_dbm = -58;
    s_link.lq_pct = 100;
    s_link.snr_db = 9;
    s_link.rf_mode = 3;
    s_link.pkt_rate_hz = 250;
    s_page = 0;
    s_pkts = 0;
}

void app_crsf_enter(void) {
    s_page = 0;
}

void app_crsf_tick(uint32_t now_ms, hal_btn_event_t up, hal_btn_event_t down,
                   hal_btn_event_t enter, hal_btn_event_t back) {
    uint8_t rx[96];
    size_t n, i;
    crsf_frame_t frame;

    (void)now_ms;
    (void)enter;
    (void)back;

    n = hal_crsf_read(rx, sizeof(rx));
    for (i = 0; i < n; i++) {
        if (crsf_parse_byte(&s_crsf, rx[i], &frame)) {
            s_pkts++;
            if (frame.type == CRSF_FRAMETYPE_RC_CHANNELS && frame.payload_len >= 22U) {
                crsf_unpack_channels(frame.payload, s_ch);
            } else if (frame.type == CRSF_FRAMETYPE_LINK_STATS && frame.payload_len >= 7U) {
                s_link.rssi_dbm = (int8_t)(-(int)frame.payload[0]);
                s_link.lq_pct = frame.payload[2];
                s_link.snr_db = (int8_t)frame.payload[3];
                s_link.rf_mode = frame.payload[5];
                s_link.pkt_rate_hz = rf_mode_to_hz(s_link.rf_mode);
                s_link.tx_pwr_idx = frame.payload[6];
            }
        }
    }

    if (down == HAL_EVT_PRESS) {
        s_page = (s_page + 1) % 4;
    } else if (up == HAL_EVT_PRESS) {
        s_page = (s_page + 3) % 4;
    }
}

void app_crsf_render(gfx_t *g, uint32_t now_ms) {
    int i;
    (void)now_ms;

    if (s_page == 0) {
        /* Dual-stick Mode 2 visualization + live RF telemetry */
        gfx_stick_box(g, 2, 12, 36, (int)s_ch[3], (int)s_ch[2], "T/Y");
        gfx_stick_box(g, 42, 12, 36, (int)s_ch[0], (int)s_ch[1], "R/P");

        gfx_printf(g, 82, 12, "LQ:%3u%%", (unsigned)s_link.lq_pct);
        gfx_progress_bar(g, 82, 21, 44, 6, (int)s_link.lq_pct);
        gfx_printf(g, 82, 30, "%4ddB", (int)s_link.rssi_dbm);
        gfx_printf(g, 82, 39, "SN:%+3d", (int)s_link.snr_db);
        gfx_printf(g, 82, 48, "%3u Hz", (unsigned)s_link.pkt_rate_hz);
        if (s_link.lq_pct < 70U) {
            gfx_draw_str_inv(g, 82, 56, " LOW LQ");
        } else {
            gfx_draw_str(g, 84, 56, "DN:CH1");
        }
    } else if (s_page == 1 || s_page == 2) {
        int base = (s_page - 1) * 8;
        gfx_printf(g, 2, 12, "ELRS CH%d-%d LQ:%u%%", base + 1, base + 8, (unsigned)s_link.lq_pct);
        for (i = 0; i < 8; i++) {
            int col = (i < 4) ? 0 : 1;
            int row = i % 4;
            int x = col * 64 + 2;
            int y = 23 + row * 10;
            gfx_printf(g, x, y, "%2d", base + i + 1);
            gfx_bar_graph(g, x + 14, y, 46, 7, (int)s_ch[base + i], 1000, 2000);
        }
    } else {
        int rssi_pct = ((int)s_link.rssi_dbm + 120) * 100 / 90;
        int snr_pct = ((int)s_link.snr_db + 10) * 100 / 25;
        if (rssi_pct < 0) rssi_pct = 0;
        if (rssi_pct > 100) rssi_pct = 100;
        if (snr_pct < 0) snr_pct = 0;
        if (snr_pct > 100) snr_pct = 100;

        if (s_link.lq_pct < 70U) {
            gfx_draw_str_inv(g, 2, 11, " ELRS LINK FAULT! ");
        } else {
            gfx_printf(g, 2, 11, "ELRS LINK  %uHz", (unsigned)s_link.pkt_rate_hz);
        }
        gfx_printf(g, 2, 22, "LQ  %3u%%", (unsigned)s_link.lq_pct);
        gfx_progress_bar(g, 56, 22, 70, 7, (int)s_link.lq_pct);

        gfx_printf(g, 2, 33, "RS %4d", (int)s_link.rssi_dbm);
        gfx_progress_bar(g, 56, 33, 70, 7, rssi_pct);

        gfx_printf(g, 2, 44, "SN %+3ddB", (int)s_link.snr_db);
        gfx_progress_bar(g, 56, 44, 70, 7, snr_pct);

        gfx_printf(g, 2, 55, "PKTS:%lu  DN:STK", (unsigned long)s_pkts);
    }
}
