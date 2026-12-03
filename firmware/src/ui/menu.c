#include "menu.h"
#include "../apps/app_msp.h"
#include "../apps/app_crsf.h"
#include "../apps/app_pwm.h"
#include "../apps/app_lipo.h"
#include "../apps/app_sniffer.h"
#include <string.h>

static const char *kAppNames[APP_ID_COUNT] = {
    "MSP FC Tuner",
    "ELRS CRSF Mon",
    "PWM ESC Test",
    "LiPo & Cont.",
    "I2C/UART Sniff"
};

static const char *kAppTags[APP_ID_COUNT] = {
    "MSP", "CRSF", "PWM", "LIPO", "BUS"
};

static gfx_t s_gfx;
static app_id_t s_active_app;
static int s_menu_sel;
static int s_menu_scroll;
static char s_toast_msg[24];
static uint32_t s_toast_until_ms;

void ui_toast_show(const char *msg, uint32_t duration_ms) {
    size_t n;
    if (!msg) return;
    n = strlen(msg);
    if (n >= sizeof(s_toast_msg)) n = sizeof(s_toast_msg) - 1U;
    memcpy(s_toast_msg, msg, n);
    s_toast_msg[n] = '\0';
    s_toast_until_ms = hal_millis() + duration_ms;
}

void os_init(void) {
    gfx_clear(&s_gfx);
    s_active_app = APP_ID_MENU;
    s_menu_sel = 0;
    s_menu_scroll = 0;
    s_toast_msg[0] = '\0';
    s_toast_until_ms = 0;

    app_msp_init();
    app_crsf_init();
    app_pwm_init();
    app_lipo_init();
    app_sniffer_init();
}

const gfx_t *os_get_gfx(void) {
    return &s_gfx;
}

app_id_t os_get_active_app(void) {
    return s_active_app;
}

static void render_status_bar(gfx_t *g) {
    uint32_t mv = hal_adc_read_mv();
    uint8_t cells = lipo_detect_cells(mv);
    const char *tag = (s_active_app == APP_ID_MENU) ? "MENU" : kAppTags[s_active_app];

    gfx_fill_rect(g, 0, 0, HAL_DISPLAY_W, 9, true);
    gfx_printf_inv(g, 2, 1, "DUKE:%-4s", tag);
    if (cells > 0U) {
        gfx_printf_inv(g, 66, 1, "%2lu.%01luV %uS",
                       (unsigned long)(mv / 1000U),
                       (unsigned long)((mv % 1000U) / 100U),
                       (unsigned)cells);
    } else {
        gfx_draw_str_inv(g, 74, 1, "NO BATT ");
    }
}

static void render_main_menu(gfx_t *g) {
    int i;
    int visible = 4;
    if (s_menu_sel < s_menu_scroll) {
        s_menu_scroll = s_menu_sel;
    } else if (s_menu_sel >= s_menu_scroll + visible) {
        s_menu_scroll = s_menu_sel - visible + 1;
    }

    for (i = 0; i < visible; i++) {
        int idx = s_menu_scroll + i;
        int y = 13 + i * 11;
        if (idx >= APP_ID_COUNT) break;
        if (idx == s_menu_sel) {
            gfx_fill_rect(g, 2, y - 1, 118, 9, true);
            gfx_printf_inv(g, 4, y, "> %-16s", kAppNames[idx]);
        } else {
            gfx_printf(g, 4, y, "  %-16s", kAppNames[idx]);
        }
    }

    /* Right scrollbar */
    gfx_rect(g, 123, 12, 4, 44, true);
    {
        int thumb_y = 13 + (s_menu_sel * 34) / (APP_ID_COUNT - 1);
        gfx_fill_rect(g, 124, thumb_y, 2, 8, true);
    }

    gfx_hline(g, 0, 56, HAL_DISPLAY_W, true);
    gfx_draw_str(g, 2, 57, "UP/DN:SEL  ENT:OPEN");
}

static void render_toast(gfx_t *g, uint32_t now_ms) {
    if (s_toast_msg[0] != '\0' && now_ms < s_toast_until_ms) {
        int len = (int)strlen(s_toast_msg);
        int w = len * 6 + 10;
        int x;
        if (w > 122) w = 122;
        x = (HAL_DISPLAY_W - w) / 2;
        gfx_fill_rect(g, x, 24, w, 15, false);
        gfx_rect(g, x, 24, w, 15, true);
        gfx_draw_str(g, x + 5, 28, s_toast_msg);
    }
}

void os_tick(uint32_t now_ms) {
    hal_btn_event_t up = hal_btn_poll(HAL_BTN_UP);
    hal_btn_event_t down = hal_btn_poll(HAL_BTN_DOWN);
    hal_btn_event_t enter = hal_btn_poll(HAL_BTN_ENTER);
    hal_btn_event_t back = hal_btn_poll(HAL_BTN_BACK);

    if (s_active_app == APP_ID_MENU) {
        if (up == HAL_EVT_PRESS) {
            s_menu_sel = (s_menu_sel + APP_ID_COUNT - 1) % APP_ID_COUNT;
            hal_buzzer_tone(1800, 15);
        } else if (down == HAL_EVT_PRESS) {
            s_menu_sel = (s_menu_sel + 1) % APP_ID_COUNT;
            hal_buzzer_tone(1600, 15);
        } else if (enter == HAL_EVT_PRESS) {
            s_active_app = (app_id_t)s_menu_sel;
            hal_buzzer_tone(2200, 25);
            switch (s_active_app) {
            case APP_ID_MSP:     app_msp_enter(); break;
            case APP_ID_CRSF:    app_crsf_enter(); break;
            case APP_ID_PWM:     app_pwm_enter(); break;
            case APP_ID_LIPO:    app_lipo_enter(); break;
            case APP_ID_SNIFFER: app_sniffer_enter(); break;
            default: break;
            }
        }
    } else {
        if (back == HAL_EVT_PRESS) {
            if (s_active_app == APP_ID_PWM) {
                app_pwm_leave();
            }
            hal_buzzer_stop();
            hal_buzzer_tone(1100, 20);
            s_active_app = APP_ID_MENU;
        } else {
            switch (s_active_app) {
            case APP_ID_MSP:     app_msp_tick(now_ms, up, down, enter, back); break;
            case APP_ID_CRSF:    app_crsf_tick(now_ms, up, down, enter, back); break;
            case APP_ID_PWM:     app_pwm_tick(now_ms, up, down, enter, back); break;
            case APP_ID_LIPO:    app_lipo_tick(now_ms, up, down, enter, back); break;
            case APP_ID_SNIFFER: app_sniffer_tick(now_ms, up, down, enter, back); break;
            default: break;
            }
        }
    }

    gfx_clear(&s_gfx);
    render_status_bar(&s_gfx);

    switch (s_active_app) {
    case APP_ID_MENU:    render_main_menu(&s_gfx); break;
    case APP_ID_MSP:     app_msp_render(&s_gfx, now_ms); break;
    case APP_ID_CRSF:    app_crsf_render(&s_gfx, now_ms); break;
    case APP_ID_PWM:     app_pwm_render(&s_gfx, now_ms); break;
    case APP_ID_LIPO:    app_lipo_render(&s_gfx, now_ms); break;
    case APP_ID_SNIFFER: app_sniffer_render(&s_gfx, now_ms); break;
    default: break;
    }

    render_toast(&s_gfx, now_ms);
    hal_display_flush(s_gfx.fb);
}
