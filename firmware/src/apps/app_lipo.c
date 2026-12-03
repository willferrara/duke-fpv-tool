#include "app_lipo.h"
#include "../ui/menu.h"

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

/* ==================== LiPo App State ==================== */
static bool s_cont_mode;
static uint32_t s_pack_mv;
static uint16_t s_cont_ohm;
static uint32_t s_cycles;
static uint32_t s_last_beep_ms;

void app_lipo_init(void) {
    s_cont_mode = false;
    s_pack_mv = 0;
    s_cont_ohm = 9999U;
    s_cycles = hal_nv_get_cycles();
    s_last_beep_ms = 0;
}

void app_lipo_enter(void) {
    s_cycles = hal_nv_get_cycles();
}

void app_lipo_tick(uint32_t now_ms, hal_btn_event_t up, hal_btn_event_t down,
                   hal_btn_event_t enter, hal_btn_event_t back) {
    (void)back;

    s_pack_mv = hal_adc_read_mv();
    s_cont_ohm = hal_continuity_read_ohm();

    if (enter == HAL_EVT_PRESS) {
        s_cont_mode = !s_cont_mode;
        if (!s_cont_mode) {
            hal_buzzer_stop();
        }
        ui_toast_show(s_cont_mode ? "CONTINUITY ON" : "LIPO MONITOR", 800);
    } else if (enter == HAL_EVT_HOLD) {
        s_cycles = 0;
        hal_nv_set_cycles(s_cycles);
        ui_toast_show("CYCLES RESET", 900);
    }

    if (!s_cont_mode) {
        if (up == HAL_EVT_PRESS) {
            s_cycles++;
            hal_nv_set_cycles(s_cycles);
        } else if (down == HAL_EVT_PRESS && s_cycles > 0U) {
            s_cycles--;
            hal_nv_set_cycles(s_cycles);
        }
    } else {
        if (s_cont_ohm < 25U) {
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
    (void)now_ms;

    if (s_cont_mode) {
        bool is_short = (s_cont_ohm < 25U);
        gfx_draw_str(g, 2, 12, "CONTINUITY BEEPER");
        if (is_short) {
            gfx_draw_str_inv(g, 18, 25, "  !! SHORT !!  ");
            gfx_printf(g, 20, 39, "R = %u Ohm (BEEP)", (unsigned)s_cont_ohm);
        } else {
            gfx_draw_str(g, 26, 25, "OPEN CIRCUIT");
            gfx_printf(g, 20, 39, "R > %u Ohm", (unsigned)s_cont_ohm);
        }
        gfx_draw_str(g, 2, 54, "ENT:LIPO MODE  BK:EXIT");
        return;
    }

    {
        uint8_t cells = lipo_detect_cells(s_pack_mv);
        uint32_t cmv = lipo_cell_mv(s_pack_mv, cells);
        int32_t delta = lipo_storage_delta_mv(cmv);
        int soc = lipo_soc_percent(cmv);
        int32_t abs_d = (delta < 0) ? -delta : delta;

        gfx_printf(g, 2, 12, "LIPO %uS  CYC:%lu", (unsigned)cells, (unsigned long)s_cycles);
        gfx_printf(g, 2, 23, "TOT:%2lu.%02luV  %u.%02uV/c",
                   (unsigned long)(s_pack_mv / 1000U),
                   (unsigned long)((s_pack_mv % 1000U) / 10U),
                   (unsigned)(cmv / 1000U),
                   (unsigned)((cmv % 1000U) / 10U));
        gfx_printf(g, 2, 34, "STOR(3.80):%c%ld.%02ldV",
                   (delta >= 0) ? '+' : '-',
                   (long)(abs_d / 1000),
                   (long)((abs_d % 1000) / 10));
        gfx_progress_bar(g, 2, 44, 92, 8, soc);
        gfx_printf(g, 98, 45, "%3d%%", soc);
        gfx_draw_str(g, 2, 55, "UP/DN:CYC ENT:CONT");
    }
}
