#include "app_lipo.h"
#include "../ui/menu.h"
#include <stdio.h>

uint8_t lipo_detect_cells(uint32_t pack_mv) {
    /* Non-overlapping 1S-6S LiPo/LiHV windows (2.8V..4.35V per cell) */
    if (pack_mv < 2500U)  return 0U;
    if (pack_mv <= 4450U) return 1U;
    if (pack_mv <= 8800U) return 2U;
    if (pack_mv <= 13200U) return 3U;
    if (pack_mv <= 17600U) return 4U;
    if (pack_mv <= 22000U) return 5U;
    if (pack_mv <= 26500U) return 6U;
    return 6U;
}

uint32_t lipo_cell_mv(uint32_t pack_mv, uint8_t cells) {
    if (cells == 0U) return 0U;
    return pack_mv / (uint32_t)cells;
}

int32_t lipo_storage_delta_mv(uint32_t cell_mv) {
    return (int32_t)cell_mv - (int32_t)LIPO_STORAGE_MV;
}

int lipo_soc_percent(uint32_t cell_mv) {
    if (cell_mv <= 3300U) return 0;
    if (cell_mv >= 4200U) return 100;
    return (int)(((cell_mv - 3300U) * 100U) / 900U);
}

const char *lipo_chem_label(uint32_t cell_mv) {
    if (cell_mv > 4220U) {
        return "LiHV";
    }
    return "LiPo";
}

const char *lipo_storage_action(int32_t delta_mv) {
    if (delta_mv > 30) {
        return "DISCHG";
    }
    if (delta_mv < -30) {
        return "CHARGE";
    }
    return "STOR OK";
}

/* ==================== LiPo App State ==================== */
typedef enum {
    LIPO_VIEW_MONITOR = 0,
    LIPO_VIEW_WAVE    = 1,
    LIPO_VIEW_CONT    = 2,
    LIPO_VIEW_COUNT   = 3
} lipo_view_t;

static lipo_view_t s_lipo_view;
static uint32_t s_pack_mv;
static uint16_t s_cont_ohm;
static uint32_t s_cycles;
static uint32_t s_last_beep_ms;
static uint32_t s_last_wave_ms;
static bool s_prev_short;
static bool s_cyc_reset_latched;
static gfx_wave_t s_vbat_wave;

uint32_t app_lipo_get_sag_mv(void) {
    int32_t lo = 0, hi = 0;
    if (!gfx_wave_stats(&s_vbat_wave, &lo, &hi) || hi <= lo) {
        return 0U;
    }
    return (uint32_t)(hi - lo);
}

void app_lipo_init(void) {
    s_lipo_view = LIPO_VIEW_MONITOR;
    s_pack_mv = 0;
    s_cont_ohm = 9999U;
    s_cycles = hal_nv_get_cycles();
    s_last_beep_ms = 0;
    s_last_wave_ms = 0;
    s_prev_short = false;
    s_cyc_reset_latched = false;
    gfx_wave_init(&s_vbat_wave);
}

void app_lipo_enter(void) {
    s_lipo_view = LIPO_VIEW_MONITOR;
    s_cycles = hal_nv_get_cycles();
    s_last_wave_ms = 0;
    s_prev_short = false;
    s_cyc_reset_latched = false;
    gfx_wave_init(&s_vbat_wave);
}

void app_lipo_tick(uint32_t now_ms, hal_btn_event_t up, hal_btn_event_t down,
                   hal_btn_event_t enter, hal_btn_event_t back) {
    uint32_t ent_held = hal_btn_held_ms(HAL_BTN_ENTER);
    (void)back;

    s_pack_mv = hal_adc_read_mv();
    s_cont_ohm = hal_continuity_read_ohm();

    if ((now_ms - s_last_wave_ms) >= 40U || s_last_wave_ms == 0U) {
        s_last_wave_ms = now_ms;
        gfx_wave_push(&s_vbat_wave, (int32_t)s_pack_mv);
    }

    if (!hal_btn_is_down(HAL_BTN_ENTER)) {
        s_cyc_reset_latched = false;
    }

    /* Hold ENTER (~1.2s) resets persistent pack cycle counter safely */
    if ((ent_held >= 1200U || enter == HAL_EVT_HOLD) && !s_cyc_reset_latched) {
        s_cyc_reset_latched = true;
        s_cycles = 0;
        hal_nv_set_cycles(s_cycles);
        hal_buzzer_tone(1900, 60);
        ui_toast_show("CYCLES RESET", 900);
    } else if (enter == HAL_EVT_PRESS) {
        s_lipo_view = (lipo_view_t)((s_lipo_view + 1) % LIPO_VIEW_COUNT);
        if (s_lipo_view != LIPO_VIEW_CONT) {
            hal_buzzer_stop();
        }
        if (s_lipo_view == LIPO_VIEW_MONITOR) {
            ui_toast_show("LIPO MONITOR", 700);
        } else if (s_lipo_view == LIPO_VIEW_WAVE) {
            ui_toast_show("VBAT SCOPE", 700);
        } else {
            ui_toast_show("CONTINUITY ON", 700);
        }
    }

    if (s_lipo_view == LIPO_VIEW_MONITOR) {
        if (up == HAL_EVT_PRESS) {
            s_cycles++;
            hal_nv_set_cycles(s_cycles);
        } else if (down == HAL_EVT_PRESS && s_cycles > 0U) {
            s_cycles--;
            hal_nv_set_cycles(s_cycles);
        }
    } else if (s_lipo_view == LIPO_VIEW_CONT) {
        bool is_short = (s_cont_ohm < 25U);
        if (is_short && !s_prev_short) {
            ui_toast_show("SHORT FAULT", 900);
        }
        s_prev_short = is_short;
        if (is_short) {
            if ((now_ms - s_last_beep_ms) >= 120U) {
                s_last_beep_ms = now_ms;
                hal_buzzer_tone(3100, 90);
            }
        } else {
            hal_buzzer_stop();
        }
    }
}

void app_lipo_render(gfx_t *g, uint32_t now_ms) {
    uint8_t cells = lipo_detect_cells(s_pack_mv);
    uint32_t cmv = lipo_cell_mv(s_pack_mv, cells);
    (void)now_ms;

    if (s_lipo_view == LIPO_VIEW_CONT) {
        bool is_short = (s_cont_ohm < 25U);
        gfx_draw_str(g, 2, 12, "CONTINUITY PROBE");
        if (is_short) {
            gfx_draw_badge(g, 22, 23, "SHORT DETECTED", true);
            gfx_printf(g, 18, 38, "R = %u Ohm (BEEP)", (unsigned)s_cont_ohm);
        } else {
            gfx_draw_badge(g, 26, 23, "OPEN CIRCUIT", false);
            gfx_printf(g, 24, 38, "R > %u Ohm", (unsigned)s_cont_ohm);
        }
        gfx_draw_context_strip(g, "ENT:MONITOR", "BK:EXIT");
        return;
    }

    if (s_lipo_view == LIPO_VIEW_WAVE) {
        uint32_t sag_mv = app_lipo_get_sag_mv();
        bool low_cell = (cells > 0U && cmv < 3500U);
        if (low_cell) {
            gfx_printf_inv(g, 2, 11, "LOW %uS %2lu.%01luV SAG:%3lu",
                           (unsigned)cells,
                           (unsigned long)(s_pack_mv / 1000U),
                           (unsigned long)((s_pack_mv % 1000U) / 100U),
                           (unsigned long)sag_mv);
        } else {
            gfx_printf(g, 2, 11, "%uS %2lu.%02luV SAG:%3lumV",
                       (unsigned)cells,
                       (unsigned long)(s_pack_mv / 1000U),
                       (unsigned long)((s_pack_mv % 1000U) / 10U),
                       (unsigned long)sag_mv);
        }
        gfx_wave_draw(g, &s_vbat_wave, 2, 20, 124, 33, 0, 26000, true, "m");
        gfx_draw_context_strip(g, "ENT:CONT", "BK:MENU");
        return;
    }

    {
        int32_t delta = lipo_storage_delta_mv(cmv);
        int soc = lipo_soc_percent(cmv);
        int32_t abs_d = (delta < 0) ? -delta : delta;
        bool low_cell = (cells > 0U && cmv < 3500U);
        char vbuf[12];
        char badge[12];

        /* Hero large voltage readout on left */
        snprintf(vbuf, sizeof(vbuf), "%2lu.%01luV",
                 (unsigned long)(s_pack_mv / 1000U),
                 (unsigned long)((s_pack_mv % 1000U) / 100U));
        gfx_draw_num_lg(g, 2, 12, vbuf);

        /* Chemistry + cell pill badge + cycle count on right */
        if (cells > 0U) {
            snprintf(badge, sizeof(badge), "%uS %s", (unsigned)cells, lipo_chem_label(cmv));
            gfx_draw_badge(g, 58, 11, badge, low_cell);
        } else {
            gfx_draw_badge(g, 58, 11, "NO PACK", true);
        }
        gfx_printf(g, 56, 22, "C:%lu %u.%02uV/c",
                   (unsigned long)s_cycles,
                   (unsigned)(cmv / 1000U),
                   (unsigned)((cmv % 1000U) / 10U));

        /* Storage helper (3.80V/cell target + action) */
        gfx_printf(g, 2, 33, "3.80:%c%ld.%02ldV %s",
                   (delta >= 0) ? '+' : '-',
                   (long)(abs_d / 1000),
                   (long)((abs_d % 1000) / 10),
                   (cells > 0U) ? lipo_storage_action(delta) : "---");

        gfx_progress_bar_ticks(g, 2, 44, 92, 8, soc, 4);
        gfx_printf(g, 98, 45, "%3d%%", soc);
        gfx_draw_context_strip(g, "U/D:CYC", "ENT:SCOPE");
    }
}
