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

static void copy_str_safe(char *dst, size_t cap, const char *src) {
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

static const char *status_tag(triage_status_t st) {
    switch (st) {
    case TRIAGE_PASS: return "OK";
    case TRIAGE_WARN: return "WN";
    case TRIAGE_FAIL: return "FL";
    default:          return "??";
    }
}

static void send_msp_probe(uint8_t cmd) {
    uint8_t wire[12];
    size_t n = msp_encode_v1(wire, sizeof(wire), '<', cmd, NULL, 0U);
    if (n > 0U) {
        hal_msp_write(wire, n);
    }
}

static void scan_i2c_bus(void) {
    uint8_t addr;
    uint8_t count = 0U;
    for (addr = 0x08U; addr <= 0x77U; addr++) {
        if (hal_i2c_probe(addr)) {
            count++;
        }
    }
    s_i2c_found = count;
}

static void poll_streams(uint32_t now_ms) {
    uint8_t buf[64];
    size_t n, i;
    msp_frame_t mf;
    crsf_frame_t cf;

    /* Periodic MSP probe */
    if (s_last_msp_poll_ms == 0U || (now_ms - s_last_msp_poll_ms) >= TRIAGE_MSP_POLL_MS) {
        s_last_msp_poll_ms = now_ms;
        send_msp_probe((uint8_t)MSP_CMD_VTX_CONFIG);
        send_msp_probe((uint8_t)MSP_CMD_ATTITUDE);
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

static void evaluate_subsystems(uint32_t now_ms) {
    hal_uart_sniff_t uart;
    const char *hint = "ALL 4 SYSTEMS GO!";
    triage_status_t worst = TRIAGE_PASS;

    /* 1. BAT: Voltage, per-cell status, and continuity/short flag */
    s_rep.pack_mv = hal_adc_read_mv();
    s_rep.cont_ohm = hal_continuity_read_ohm();
    s_rep.bat_short = (s_rep.cont_ohm < TRIAGE_SHORT_OHM_THRESH);
    s_rep.cells = lipo_detect_cells(s_rep.pack_mv);
    s_rep.cell_mv = lipo_cell_mv(s_rep.pack_mv, s_rep.cells);

    if (s_rep.bat_short) {
        s_rep.bat_status = TRIAGE_FAIL;
        copy_str_safe(s_rep.bat_label, sizeof(s_rep.bat_label), "SHORT");
    } else if (s_rep.cells == 0U) {
        s_rep.bat_status = TRIAGE_WARN;
        copy_str_safe(s_rep.bat_label, sizeof(s_rep.bat_label), "NO-BAT");
    } else if (s_rep.cell_mv < TRIAGE_CELL_LOW_MV) {
        s_rep.bat_status = TRIAGE_FAIL;
        copy_str_safe(s_rep.bat_label, sizeof(s_rep.bat_label), "LOW");
    } else if (s_rep.cell_mv > TRIAGE_CELL_OVER_MV) {
        s_rep.bat_status = TRIAGE_FAIL;
        copy_str_safe(s_rep.bat_label, sizeof(s_rep.bat_label), "OVER");
    } else if (s_rep.cell_mv <= TRIAGE_CELL_STOR_MAX_MV) {
        s_rep.bat_status = TRIAGE_WARN;
        copy_str_safe(s_rep.bat_label, sizeof(s_rep.bat_label), "STOR");
    } else {
        s_rep.bat_status = TRIAGE_PASS;
        copy_str_safe(s_rep.bat_label, sizeof(s_rep.bat_label), "OK");
    }

    /* 2. CRS: LQ%, RSSI, and frame activity */
    if (s_rep.crsf_frames == 0U || (now_ms - s_last_crsf_rx_ms) > TRIAGE_CRSF_STALE_MS) {
        s_rep.crs_status = TRIAGE_FAIL;
        copy_str_safe(s_rep.crs_label, sizeof(s_rep.crs_label), "NO-RX");
    } else if (s_rep.lq_pct < 75U || s_rep.rssi_dbm < -90) {
        s_rep.crs_status = TRIAGE_WARN;
        copy_str_safe(s_rep.crs_label, sizeof(s_rep.crs_label), "WEAK");
    } else {
        s_rep.crs_status = TRIAGE_PASS;
        copy_str_safe(s_rep.crs_label, sizeof(s_rep.crs_label), "OK");
    }

    /* 3. MSP: FC/VTX link status */
    if (s_rep.msp_frames == 0U || (now_ms - s_last_msp_rx_ms) > TRIAGE_MSP_STALE_MS) {
        s_rep.msp_status = TRIAGE_FAIL;
    } else {
        s_rep.msp_status = TRIAGE_PASS;
    }

    /* 4. BUS: I2C & UART stream summary */
    memset(&uart, 0, sizeof(uart));
    hal_uart_sniff_poll(&uart);
    s_rep.i2c_count = s_i2c_found;
    s_rep.uart_active = uart.detected;

    if (s_rep.bat_short || s_rep.i2c_count > 32U) {
        s_rep.bus_status = TRIAGE_FAIL;
    } else if (s_rep.i2c_count > 0U && s_rep.uart_active) {
        s_rep.bus_status = TRIAGE_PASS;
    } else if (s_rep.i2c_count > 0U || s_rep.uart_active) {
        s_rep.bus_status = TRIAGE_WARN;
    } else {
        s_rep.bus_status = TRIAGE_FAIL;
    }

    /* Prioritize actionable fault hint (most critical safety fault first) */
    if (s_rep.bat_short) {
        hint = "SHORT! UNPLUG BATT";
    } else if (s_rep.bat_status == TRIAGE_FAIL) {
        hint = (s_rep.cell_mv > TRIAGE_CELL_OVER_MV) ? "OVERVOLT! CHECK VDIV" : "LOW CELL! DO NOT FLY";
    } else if (s_rep.crs_status == TRIAGE_FAIL) {
        hint = "NO-RX! CHECK ELRS";
    } else if (s_rep.msp_status == TRIAGE_FAIL) {
        hint = "NO-FC! CHECK MSP TX";
    } else if (s_rep.bus_status == TRIAGE_FAIL) {
        hint = "BUS SILENT OR SHORT";
    } else if (s_rep.crs_status == TRIAGE_WARN) {
        hint = "WEAK RF! CHECK ANT";
    } else if (s_rep.bat_status == TRIAGE_WARN) {
        hint = (s_rep.cells == 0U) ? "PLUG 1S-6S PACK IN" : "STOR PACK - CHARGE";
    } else if (s_rep.bus_status == TRIAGE_WARN) {
        hint = "PARTIAL BUS SIGNAL";
    }

    if (s_rep.bat_status > worst) worst = s_rep.bat_status;
    if (s_rep.crs_status > worst) worst = s_rep.crs_status;
    if (s_rep.msp_status > worst) worst = s_rep.msp_status;
    if (s_rep.bus_status > worst) worst = s_rep.bus_status;

    s_rep.overall = worst;
    copy_str_safe(s_rep.hint, sizeof(s_rep.hint), hint);
}

void app_triage_init(void) {
    memset(&s_rep, 0, sizeof(s_rep));
    msp_parser_init(&s_msp_parser);
    crsf_parser_init(&s_crsf_parser);
    s_last_msp_poll_ms = 0U;
    s_last_msp_rx_ms = 0U;
    s_last_crsf_rx_ms = 0U;
    s_i2c_found = 0U;
    copy_str_safe(s_rep.bat_label, sizeof(s_rep.bat_label), "NO-BAT");
    copy_str_safe(s_rep.crs_label, sizeof(s_rep.crs_label), "NO-RX");
    copy_str_safe(s_rep.hint, sizeof(s_rep.hint), "SCANNING...");
}

void app_triage_rescan(uint32_t now_ms) {
    memset(&s_rep, 0, sizeof(s_rep));
    msp_parser_init(&s_msp_parser);
    crsf_parser_init(&s_crsf_parser);
    s_last_msp_poll_ms = 0U;
    s_last_msp_rx_ms = 0U;
    s_last_crsf_rx_ms = 0U;
    scan_i2c_bus();
    poll_streams(now_ms);
    evaluate_subsystems(now_ms);
}

void app_triage_enter(void) {
    app_triage_rescan(hal_millis());
}

void app_triage_tick(uint32_t now_ms, hal_btn_event_t up, hal_btn_event_t down,
                     hal_btn_event_t enter, hal_btn_event_t back) {
    (void)up;
    (void)down;
    (void)back;

    if (enter == HAL_EVT_PRESS) {
        app_triage_rescan(now_ms);
        hal_buzzer_tone(2100, 20);
        ui_toast_show("TRIAGE SCAN", 700);
        return;
    }

    poll_streams(now_ms);
    evaluate_subsystems(now_ms);
}

void app_triage_render(gfx_t *g, uint32_t now_ms) {
    (void)now_ms;

    /* Row 1: BAT */
    if (s_rep.bat_short) {
        gfx_printf(g, 2, 11, "BAT[%s] SHORT %uOhm",
                   status_tag(s_rep.bat_status), (unsigned)s_rep.cont_ohm);
    } else if (s_rep.cells > 0U) {
        gfx_printf(g, 2, 11, "BAT[%s] %uS %lu.%02luV %s",
                   status_tag(s_rep.bat_status),
                   (unsigned)s_rep.cells,
                   (unsigned long)(s_rep.cell_mv / 1000U),
                   (unsigned long)((s_rep.cell_mv % 1000U) / 10U),
                   s_rep.bat_label);
    } else {
        gfx_printf(g, 2, 11, "BAT[%s] NO PACK", status_tag(s_rep.bat_status));
    }

    /* Row 2: CRS */
    if (s_rep.crs_status == TRIAGE_FAIL) {
        gfx_printf(g, 2, 20, "CRS[%s] NO-RX LINK", status_tag(s_rep.crs_status));
    } else {
        gfx_printf(g, 2, 20, "CRS[%s] LQ%3u %ddB",
                   status_tag(s_rep.crs_status),
                   (unsigned)s_rep.lq_pct,
                   (int)s_rep.rssi_dbm);
    }

    /* Row 3: MSP */
    if (s_rep.msp_status == TRIAGE_FAIL) {
        gfx_printf(g, 2, 29, "MSP[%s] NO-FC LINK", status_tag(s_rep.msp_status));
    } else if (s_rep.has_vtx) {
        gfx_printf(g, 2, 29, "MSP[%s] %s%u %s",
                   status_tag(s_rep.msp_status),
                   vtx_band_label(s_rep.vtx_band),
                   (unsigned)s_rep.vtx_ch,
                   vtx_power_label(s_rep.vtx_pwr));
    } else {
        gfx_printf(g, 2, 29, "MSP[%s] FC LINK OK", status_tag(s_rep.msp_status));
    }

    /* Row 4: BUS */
    if (s_rep.bat_short || s_rep.i2c_count > 32U) {
        gfx_printf(g, 2, 38, "BUS[%s] BUS SHORT!", status_tag(s_rep.bus_status));
    } else if (s_rep.bus_status == TRIAGE_FAIL) {
        gfx_printf(g, 2, 38, "BUS[%s] SILENT BUS", status_tag(s_rep.bus_status));
    } else {
        gfx_printf(g, 2, 38, "BUS[%s] %uI2C %s",
                   status_tag(s_rep.bus_status),
                   (unsigned)s_rep.i2c_count,
                   s_rep.uart_active ? "+UART" : "NO-U");
    }

    /* Actionable fault hint bar */
    gfx_hline(g, 0, 47, HAL_DISPLAY_W, true);
    if (s_rep.overall == TRIAGE_FAIL) {
        gfx_fill_rect(g, 0, 48, HAL_DISPLAY_W, 9, true);
        gfx_draw_str_inv(g, 2, 49, s_rep.hint);
    } else {
        gfx_draw_str(g, 2, 49, s_rep.hint);
    }

    gfx_draw_str(g, 2, 57, "ENT:RESCAN  BK:MENU");
}

const triage_report_t *app_triage_get_report(void) {
    return &s_rep;
}
