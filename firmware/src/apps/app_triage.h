#ifndef DUKE_FPV_APP_TRIAGE_H
#define DUKE_FPV_APP_TRIAGE_H

#include <stdint.h>
#include <stdbool.h>
#include "../ui/gfx.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    TRIAGE_PASS = 0,
    TRIAGE_WARN = 1,
    TRIAGE_FAIL = 2
} triage_status_t;

typedef struct {
    /* BAT subsystem */
    triage_status_t bat_status;
    uint32_t pack_mv;
    uint32_t cell_mv;
    uint8_t cells;
    uint16_t cont_ohm;
    bool bat_short;
    char bat_label[8]; /* "OK", "LOW", "STOR", "SHORT", "NO-BAT", "OVER" */

    /* CRS subsystem */
    triage_status_t crs_status;
    uint8_t lq_pct;
    int8_t rssi_dbm;
    uint32_t crsf_frames;
    char crs_label[8]; /* "OK", "WEAK", "NO-RX" */

    /* MSP subsystem */
    triage_status_t msp_status;
    uint32_t msp_frames;
    uint8_t vtx_band;
    uint8_t vtx_ch;
    uint8_t vtx_pwr;
    bool has_vtx;

    /* BUS subsystem */
    triage_status_t bus_status;
    uint8_t i2c_count;
    bool uart_active;

    /* Overall status, v0.4 Health Score (0..100%), verdict & #1 root cause */
    triage_status_t overall;
    uint8_t health_score;
    char verdict[10];    /* "GO", "CAUTION", "FAULT" */
    char root_cause[24]; /* Ranked #1 probable root cause */
    char hint[24];
} triage_report_t;

void app_triage_init(void);
void app_triage_enter(void);
void app_triage_tick(uint32_t now_ms, hal_btn_event_t up, hal_btn_event_t down,
                     hal_btn_event_t enter, hal_btn_event_t back);
void app_triage_render(gfx_t *g, uint32_t now_ms);

/* Inspectable helpers for automated verification */
void app_triage_rescan(uint32_t now_ms);
const triage_report_t *app_triage_get_report(void);

#ifdef __cplusplus
}
#endif

#endif /* DUKE_FPV_APP_TRIAGE_H */
