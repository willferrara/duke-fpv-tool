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
static int s_crsf_page; /* 0: DUAL STICKS, 1: CH1-8, 2: CH9-16, 3: LINK STATS */
static uint32_t s_crsf_pkts;
static uint32_t s_crsf_last_rx_ms;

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
    s_crsf_page = 0;
    s_crsf_pkts = 0;
    s_crsf_last_rx_ms = 0;
}

void app_crsf_enter(void) {
    s_crsf_page = 0;
}

void app_crsf_tick(uint32_t now_ms, hal_btn_event_t up, hal_btn_event_t down,
                   hal_btn_event_t enter, hal_btn_event_t back) {
    uint8_t rx[96];
    size_t n, i;
    crsf_frame_t frame;

    (void)back;

    n = hal_crsf_read(rx, sizeof(rx));
    for (i = 0; i < n; i++) {
        if (crsf_parse_byte(&s_crsf, rx[i], &frame)) {
            s_crsf_pkts++;
            s_crsf_last_rx_ms = now_ms;
            if (frame.type == CRSF_FRAMETYPE_RC_CHANNELS && frame.payload_len >= 22U) {
                crsf_unpack_channels(frame.payload, s_ch);
            } else if (frame.type == CRSF_FRAMETYPE_LINK_STATS && frame.payload_len >= 7U) {
                s_link.rssi_dbm = (int8_t)(-(int)frame.payload[0]);
                s_link.lq_pct = frame.payload[2];
                s_link.snr_db = (int8_t)frame.payload[3];
                s_link.rf_mode = frame.payload[5];
                s_link.pkt_rate_hz = crsf_rf_mode_hz(s_link.rf_mode);
                s_link.tx_pwr_idx = frame.payload[6];
            }
        }
    }

    if (down == HAL_EVT_PRESS || enter == HAL_EVT_PRESS) {
        s_crsf_page = (s_crsf_page + 1) % 4;
    } else if (up == HAL_EVT_PRESS) {
        s_crsf_page = (s_crsf_page + 3) % 4;
    }
}

void app_crsf_render(gfx_t *g, uint32_t now_ms) {
    int i;
    bool active = (s_crsf_pkts > 0U && (now_ms - s_crsf_last_rx_ms) <= 1500U);
    link_grade_t grade = crsf_grade_link(s_link.lq_pct, s_link.rssi_dbm, s_link.snr_db, active);
    const char *grade_str = crsf_grade_label(grade);

    if (s_crsf_page == 0) {
        /* Dual-stick Mode 2 visualization + live RF telemetry + Link Grade pill */
        gfx_stick_box(g, 2, 11, 35, (int)s_ch[3], (int)s_ch[2], "T/Y");
        gfx_stick_box(g, 41, 11, 35, (int)s_ch[0], (int)s_ch[1], "R/P");

        gfx_draw_badge(g, 82, 11, grade_str, (grade >= LINK_GRADE_WEAK));
        gfx_printf(g, 82, 22, "LQ:%3u%%", (unsigned)s_link.lq_pct);
        gfx_progress_bar_ticks(g, 82, 30, 44, 6, (int)s_link.lq_pct, 4);
        gfx_printf(g, 82, 38, "%4ddB", (int)s_link.rssi_dbm);
        gfx_printf(g, 82, 47, "%3uHz", (unsigned)s_link.pkt_rate_hz);
        gfx_draw_context_strip(g, "U/D:PAGE", "BK:MENU");
    } else if (s_crsf_page == 1 || s_crsf_page == 2) {
        int base = (s_crsf_page - 1) * 8;
        gfx_printf(g, 2, 11, "ELRS CH%d-%d %s", base + 1, base + 8, grade_str);
        for (i = 0; i < 8; i++) {
            int col = (i < 4) ? 0 : 1;
            int row = i % 4;
            int x = col * 64 + 2;
            int y = 21 + row * 8;
            gfx_printf(g, x, y, "%2d", base + i + 1);
            gfx_bar_graph(g, x + 14, y, 46, 6, (int)s_ch[base + i], 1000, 2000);
        }
        gfx_draw_context_strip(g, "U/D:PAGE", "BK:MENU");
    } else {
        int rssi_pct = ((int)s_link.rssi_dbm + 120) * 100 / 90;
        int snr_pct = ((int)s_link.snr_db + 10) * 100 / 25;
        int margin_db = crsf_link_margin_db(s_link.rssi_dbm, s_link.pkt_rate_hz);
        if (rssi_pct < 0) rssi_pct = 0;
        if (rssi_pct > 100) rssi_pct = 100;
        if (snr_pct < 0) snr_pct = 0;
        if (snr_pct > 100) snr_pct = 100;

        gfx_draw_badge(g, 2, 11, grade_str, (grade >= LINK_GRADE_WEAK));
        gfx_printf(g, 34, 12, "%3uHz MGN:%+2ddB",
                   (unsigned)s_link.pkt_rate_hz, margin_db);

        gfx_printf(g, 2, 22, "LQ %3u%%", (unsigned)s_link.lq_pct);
        gfx_progress_bar_ticks(g, 52, 22, 74, 7, (int)s_link.lq_pct, 4);

        gfx_printf(g, 2, 32, "RS %4d", (int)s_link.rssi_dbm);
        gfx_progress_bar_ticks(g, 52, 32, 74, 7, rssi_pct, 4);

        gfx_printf(g, 2, 42, "SN %+3ddB", (int)s_link.snr_db);
        gfx_progress_bar_ticks(g, 52, 42, 74, 7, snr_pct, 4);

        gfx_draw_context_strip(g, "U/D:STICKS", "BK:MENU");
    }
}
