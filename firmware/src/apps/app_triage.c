#include "app_triage.h"
#include "app_lipo.h"
#include "app_msp.h"
#include "app_crsf.h"
#include "../profiles/msp_crsf_defs.h"
#include "../ui/menu.h"
#include <string.h>
#include <stdio.h>

#define TRIAGE_SHORT_OHM_THRESH   50U
#define TRIAGE_CELL_LOW_MV        3500U
#define TRIAGE_CELL_STOR_MAX_MV   3830U
#define TRIAGE_CELL_OVER_MV       4250U
#define TRIAGE_CRSF_STALE_MS      1500U
#define TRIAGE_MSP_STALE_MS       1800U
#define TRIAGE_MSP_POLL_MS        300U

static triage_report_t s_rep;
static msp_parser_t s_msp_parser;
static crsf_parser_t s_crsf_parser;
static uint32_t s_last_msp_poll_ms;
static uint32_t s_last_msp_rx_ms;
static uint32_t s_last_crsf_rx_ms;
static uint8_t s_i2c_found;
static bool s_detail_view;

static void triage_copy_str(char *dst, size_t cap, const char *src) {
    size_t n;
    if (!dst || cap == 0U) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    n = strlen(src);
    if (n >= cap) n = cap - 1U;
    memcpy(dst, src, n);
    dst[n] = '\0';
}

static const char *triage_status_tag(triage_status_t st) {
    switch (st) {
    case TRIAGE_PASS: return "OK";
    case TRIAGE_WARN: return "WN";
    case TRIAGE_FAIL: return "FL";
    default:          return "??";
    }
}

static void triage_send_msp_probe(uint8_t cmd) {
    uint8_t wire[12];
    size_t n = msp_encode_v1(wire, sizeof(wire), '<', cmd, NULL, 0U);
    if (n > 0U) {
        (void)hal_msp_write(wire, n);
    }
}

static void triage_scan_i2c_bus(void) {
    uint8_t addr;
    uint8_t count = 0U;
    for (addr = 0x08U; addr <= 0x77U; addr++) {
        if (hal_i2c_probe(addr)) {
            count++;
        }
    }
    s_i2c_found = count;
}

static void triage_poll_streams(uint32_t now_ms) {
    uint8_t buf[64];
    size_t n, i;
    msp_frame_t mf;
    crsf_frame_t cf;

    /* Periodic MSP probe */
    if (s_last_msp_poll_ms == 0U || (now_ms - s_last_msp_poll_ms) >= TRIAGE_MSP_POLL_MS) {
        s_last_msp_poll_ms = now_ms;
        triage_send_msp_probe((uint8_t)MSP_CMD_VTX_CONFIG);
        triage_send_msp_probe((uint8_t)MSP_CMD_ATTITUDE);
    }

    /* Drain MSP responses */
    n = hal_msp_read(buf, sizeof(buf));
    for (i = 0U; i < n; i++) {
        if (msp_parse_byte(&s_msp_parser, buf[i], &mf)) {
            s_rep.msp_frames++;
            s_last_msp_rx_ms = now_ms;
            if (mf.cmd == (uint8_t)MSP_CMD_VTX_CONFIG && mf.size >= 4U) {
                s_rep.vtx_band = mf.payload[1];
                s_rep.vtx_ch   = mf.payload[2];
                s_rep.vtx_pwr  = mf.payload[3];
                s_rep.has_vtx  = true;
            }
        }
    }

    /* Drain CRSF frames */
    n = hal_crsf_read(buf, sizeof(buf));
    for (i = 0U; i < n; i++) {
        if (crsf_parse_byte(&s_crsf_parser, buf[i], &cf)) {
            s_rep.crsf_frames++;
            s_last_crsf_rx_ms = now_ms;
            if (cf.type == (uint8_t)CRSF_FRAMETYPE_LINK_STATS && cf.payload_len >= 10U) {
                s_rep.rssi_dbm = (int8_t)(-(int)cf.payload[0]);
                s_rep.lq_pct   = cf.payload[2];
            }
        }
    }
}

static void triage_evaluate(uint32_t now_ms) {
    hal_uart_sniff_t uart;
    const char *hint = "ALL 4 SYSTEMS GO!";
    const char *cause = "ALL SYSTEMS GO";
    triage_status_t worst = TRIAGE_PASS;
    uint32_t score = 0U;
    bool critical_fault = false;

    /* 1. BAT (35 pts): Voltage, per-cell status, and continuity/short flag */
    s_rep.pack_mv = hal_adc_read_mv();
    s_rep.cont_ohm = hal_continuity_read_ohm();
    s_rep.bat_short = (s_rep.cont_ohm < TRIAGE_SHORT_OHM_THRESH);
    s_rep.cells = lipo_detect_cells(s_rep.pack_mv);
    s_rep.cell_mv = lipo_cell_mv(s_rep.pack_mv, s_rep.cells);

    if (s_rep.bat_short) {
        s_rep.bat_status = TRIAGE_FAIL;
        triage_copy_str(s_rep.bat_label, sizeof(s_rep.bat_label), "SHORT");
    } else if (s_rep.cells == 0U) {
        s_rep.bat_status = TRIAGE_WARN;
        triage_copy_str(s_rep.bat_label, sizeof(s_rep.bat_label), "NO-BAT");
    } else if (s_rep.cell_mv < TRIAGE_CELL_LOW_MV) {
        s_rep.bat_status = TRIAGE_FAIL;
        triage_copy_str(s_rep.bat_label, sizeof(s_rep.bat_label), "LOW");
    } else if (s_rep.cell_mv > TRIAGE_CELL_OVER_MV) {
        s_rep.bat_status = TRIAGE_FAIL;
        triage_copy_str(s_rep.bat_label, sizeof(s_rep.bat_label), "OVER");
    } else if (s_rep.cell_mv <= TRIAGE_CELL_STOR_MAX_MV) {
        s_rep.bat_status = TRIAGE_WARN;
        triage_copy_str(s_rep.bat_label, sizeof(s_rep.bat_label), "STOR");
    } else {
        s_rep.bat_status = TRIAGE_PASS;
        triage_copy_str(s_rep.bat_label, sizeof(s_rep.bat_label), "OK");
    }

    if (s_rep.bat_status == TRIAGE_PASS) score += 35U;
    else if (s_rep.bat_status == TRIAGE_WARN) score += 20U;

    /* 2. CRS (25 pts): LQ%, RSSI, and frame activity */
    if (s_rep.crsf_frames == 0U || (now_ms - s_last_crsf_rx_ms) > TRIAGE_CRSF_STALE_MS) {
        s_rep.crs_status = TRIAGE_FAIL;
        triage_copy_str(s_rep.crs_label, sizeof(s_rep.crs_label), "NO-RX");
    } else if (s_rep.lq_pct < 75U || s_rep.rssi_dbm < -90) {
        s_rep.crs_status = TRIAGE_WARN;
        triage_copy_str(s_rep.crs_label, sizeof(s_rep.crs_label), "WEAK");
    } else {
        s_rep.crs_status = TRIAGE_PASS;
        triage_copy_str(s_rep.crs_label, sizeof(s_rep.crs_label), "OK");
    }

    if (s_rep.crs_status == TRIAGE_PASS) score += 25U;
    else if (s_rep.crs_status == TRIAGE_WARN) score += 12U;

    /* 3. MSP (20 pts): FC/VTX link status */
    if (s_rep.msp_frames == 0U || (now_ms - s_last_msp_rx_ms) > TRIAGE_MSP_STALE_MS) {
        s_rep.msp_status = TRIAGE_FAIL;
    } else {
        s_rep.msp_status = TRIAGE_PASS;
        score += 20U;
    }

    /* 4. BUS (20 pts): I2C & UART stream summary */
    memset(&uart, 0, sizeof(uart));
    hal_uart_sniff_poll(&uart);
    s_rep.i2c_count = s_i2c_found;
    s_rep.uart_active = uart.detected;

    if (s_rep.bat_short || s_rep.i2c_count > 32U) {
        s_rep.bus_status = TRIAGE_FAIL;
    } else if (s_rep.i2c_count > 0U && s_rep.uart_active) {
        s_rep.bus_status = TRIAGE_PASS;
        score += 20U;
    } else if (s_rep.i2c_count > 0U || s_rep.uart_active) {
        s_rep.bus_status = TRIAGE_WARN;
        score += 10U;
    } else {
        s_rep.bus_status = TRIAGE_FAIL;
    }

    /* Cap score severely on a direct short-circuit */
    if (s_rep.bat_short && score > 15U) {
        score = 15U;
    }
    if (score > 100U) {
        score = 100U;
    }

    /* Rank #1 probable root cause & actionable fault hint (most critical first) */
    if (s_rep.bat_short) {
        cause = "SHORT DETECTED";
        hint  = "SHORT! UNPLUG BATT";
    } else if (s_rep.bat_status == TRIAGE_FAIL) {
        if (s_rep.cell_mv > TRIAGE_CELL_OVER_MV) {
            cause = "OVERVOLT PACK";
            hint  = "OVERVOLT! CHECK VDIV";
        } else {
            cause = "LOW CELL";
            hint  = "LOW CELL! DO NOT FLY";
        }
    } else if (s_rep.crs_status == TRIAGE_FAIL) {
        cause = "RX NO LINK";
        hint  = "NO-RX! CHECK ELRS";
    } else if (s_rep.msp_status == TRIAGE_FAIL) {
        cause = "FC UART SILENT";
        hint  = "NO-FC! CHECK MSP TX";
    } else if (s_rep.bus_status == TRIAGE_FAIL) {
        cause = "I2C BUS EMPTY";
        hint  = "BUS SILENT OR SHORT";
    } else if (s_rep.crs_status == TRIAGE_WARN) {
        cause = "WEAK RF LINK";
        hint  = "WEAK RF! CHECK ANT";
    } else if (s_rep.bat_status == TRIAGE_WARN) {
        cause = (s_rep.cells == 0U) ? "NO PACK PLUGGED" : "STORAGE CHARGE";
        hint  = (s_rep.cells == 0U) ? "PLUG 1S-6S PACK IN" : "STOR PACK - CHARGE";
    } else if (s_rep.bus_status == TRIAGE_WARN) {
        cause = (s_rep.i2c_count == 0U) ? "I2C BUS EMPTY" : "UART IDLE";
        hint  = "PARTIAL BUS SIGNAL";
    }

    if (s_rep.bat_status > worst) worst = s_rep.bat_status;
    if (s_rep.crs_status > worst) worst = s_rep.crs_status;
    if (s_rep.msp_status > worst) worst = s_rep.msp_status;
    if (s_rep.bus_status > worst) worst = s_rep.bus_status;

    critical_fault = (worst == TRIAGE_FAIL);
    s_rep.overall = worst;
    s_rep.health_score = (uint8_t)score;
    triage_copy_str(s_rep.verdict, sizeof(s_rep.verdict),
                    fpv_health_verdict(s_rep.health_score, critical_fault));
    triage_copy_str(s_rep.root_cause, sizeof(s_rep.root_cause), cause);
    triage_copy_str(s_rep.hint, sizeof(s_rep.hint), hint);
}

void app_triage_init(void) {
    memset(&s_rep, 0, sizeof(s_rep));
    msp_parser_init(&s_msp_parser);
    crsf_parser_init(&s_crsf_parser);
    s_last_msp_poll_ms = 0U;
    s_last_msp_rx_ms = 0U;
    s_last_crsf_rx_ms = 0U;
    s_i2c_found = 0U;
    s_detail_view = false;
    triage_copy_str(s_rep.bat_label, sizeof(s_rep.bat_label), "NO-BAT");
    triage_copy_str(s_rep.crs_label, sizeof(s_rep.crs_label), "NO-RX");
    triage_copy_str(s_rep.verdict, sizeof(s_rep.verdict), "CAUTION");
    triage_copy_str(s_rep.root_cause, sizeof(s_rep.root_cause), "SCANNING...");
    triage_copy_str(s_rep.hint, sizeof(s_rep.hint), "SCANNING...");
}

void app_triage_rescan(uint32_t now_ms) {
    memset(&s_rep, 0, sizeof(s_rep));
    msp_parser_init(&s_msp_parser);
    crsf_parser_init(&s_crsf_parser);
    s_last_msp_poll_ms = 0U;
    s_last_msp_rx_ms = 0U;
    s_last_crsf_rx_ms = 0U;
    triage_scan_i2c_bus();
    triage_poll_streams(now_ms);
    triage_evaluate(now_ms);
}

void app_triage_enter(void) {
    s_detail_view = false;
    app_triage_rescan(hal_millis());
}

void app_triage_tick(uint32_t now_ms, hal_btn_event_t up, hal_btn_event_t down,
                     hal_btn_event_t enter, hal_btn_event_t back) {
    (void)back;

    if (up == HAL_EVT_PRESS || down == HAL_EVT_PRESS) {
        s_detail_view = !s_detail_view;
        hal_buzzer_tone(1750, 12);
    }

    if (enter == HAL_EVT_PRESS) {
        app_triage_rescan(now_ms);
        hal_buzzer_tone(2100, 20);
        ui_toast_show("TRIAGE SCAN", 700);
        return;
    }

    triage_poll_streams(now_ms);
    triage_evaluate(now_ms);
}

void app_triage_render(gfx_t *g, uint32_t now_ms) {
    (void)now_ms;

    if (!s_detail_view) {
        /* Hero Health Score + Verdict Badge + 2x2 Subsystem Matrix */
        char score_buf[8];
        snprintf(score_buf, sizeof(score_buf), "%3u%%", (unsigned)s_rep.health_score);
        gfx_draw_num_lg(g, 2, 12, score_buf);
        gfx_draw_badge(g, 2, 24, s_rep.verdict, (s_rep.overall != TRIAGE_PASS));

        /* Compact 2x2 subsystem matrix on right */
        gfx_round_rect(g, 52, 11, 74, 24, true);
        gfx_printf(g, 55, 14, "B:%s", triage_status_tag(s_rep.bat_status));
        gfx_printf(g, 92, 14, "C:%s", triage_status_tag(s_rep.crs_status));
        gfx_printf(g, 55, 24, "M:%s", triage_status_tag(s_rep.msp_status));
        gfx_printf(g, 92, 24, "I:%s", triage_status_tag(s_rep.bus_status));

        /* Ticked health bar */
        gfx_progress_bar_ticks(g, 2, 37, 124, 6, (int)s_rep.health_score, 4);

        /* #1 Ranked probable root cause banner */
        if (s_rep.overall == TRIAGE_FAIL) {
            gfx_fill_rect(g, 0, 45, HAL_DISPLAY_W, 9, true);
            gfx_printf_inv(g, 2, 46, "#1 %s", s_rep.root_cause);
        } else {
            gfx_printf(g, 2, 46, "#1 %s", s_rep.root_cause);
        }

        gfx_draw_context_strip(g, "ENT:SCAN", "U/D:DETAIL");
        return;
    }

    /* Detailed 4-Subsystem Matrix View */
    if (s_rep.bat_short) {
        gfx_printf(g, 2, 11, "BAT[%s] SHORT %uOhm",
                   triage_status_tag(s_rep.bat_status), (unsigned)s_rep.cont_ohm);
    } else if (s_rep.cells > 0U) {
        gfx_printf(g, 2, 11, "BAT[%s] %uS %lu.%02luV %s",
                   triage_status_tag(s_rep.bat_status),
                   (unsigned)s_rep.cells,
                   (unsigned long)(s_rep.cell_mv / 1000U),
                   (unsigned long)((s_rep.cell_mv % 1000U) / 10U),
                   s_rep.bat_label);
    } else {
        gfx_printf(g, 2, 11, "BAT[%s] NO PACK", triage_status_tag(s_rep.bat_status));
    }

    if (s_rep.crs_status == TRIAGE_FAIL) {
        gfx_printf(g, 2, 20, "CRS[%s] NO-RX LINK", triage_status_tag(s_rep.crs_status));
    } else {
        gfx_printf(g, 2, 20, "CRS[%s] LQ%3u %ddB",
                   triage_status_tag(s_rep.crs_status),
                   (unsigned)s_rep.lq_pct,
                   (int)s_rep.rssi_dbm);
    }

    if (s_rep.msp_status == TRIAGE_FAIL) {
        gfx_printf(g, 2, 29, "MSP[%s] NO-FC LINK", triage_status_tag(s_rep.msp_status));
    } else if (s_rep.has_vtx) {
        gfx_printf(g, 2, 29, "MSP[%s] %s%u %s",
                   triage_status_tag(s_rep.msp_status),
                   vtx_band_label(s_rep.vtx_band),
                   (unsigned)s_rep.vtx_ch,
                   vtx_power_label(s_rep.vtx_pwr));
    } else {
        gfx_printf(g, 2, 29, "MSP[%s] FC LINK OK", triage_status_tag(s_rep.msp_status));
    }

    if (s_rep.bat_short || s_rep.i2c_count > 32U) {
        gfx_printf(g, 2, 38, "BUS[%s] BUS SHORT!", triage_status_tag(s_rep.bus_status));
    } else if (s_rep.bus_status == TRIAGE_FAIL) {
        gfx_printf(g, 2, 38, "BUS[%s] SILENT BUS", triage_status_tag(s_rep.bus_status));
    } else {
        gfx_printf(g, 2, 38, "BUS[%s] %uI2C %s",
                   triage_status_tag(s_rep.bus_status),
                   (unsigned)s_rep.i2c_count,
                   s_rep.uart_active ? "+UART" : "NO-U");
    }

    gfx_printf(g, 2, 46, "SCORE:%3u%% %s", (unsigned)s_rep.health_score, s_rep.verdict);
    gfx_draw_context_strip(g, "ENT:SCAN", "U/D:SCORE");
}

const triage_report_t *app_triage_get_report(void) {
    return &s_rep;
}
