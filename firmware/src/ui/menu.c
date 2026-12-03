#include "menu.h"
#include "../apps/app_triage.h"
#include "../apps/app_msp.h"
#include "../apps/app_crsf.h"
#include "../apps/app_pwm.h"
#include "../apps/app_lipo.h"
#include "../apps/app_sniffer.h"
#include "../apps/app_settings.h"
#include <string.h>

#define BOOT_SPLASH_DURATION_MS 1400U

static const char *kAppNames[APP_ID_COUNT] = {
    "Field Triage",
    "MSP FC Tuner",
    "ELRS CRSF Mon",
    "PWM ESC Test",
    "LiPo & Cont.",
    "I2C/UART Sniff",
    "Settings"
};

static const char *kAppTags[APP_ID_COUNT] = {
    "TRI", "MSP", "CRSF", "PWM", "LIPO", "BUS", "CFG"
};

static gfx_t s_gfx;
static app_id_t s_active_app;
static int s_menu_sel;
static int s_menu_scroll;

/* Toast banner state */
static char s_toast_msg[24];
static uint32_t s_toast_until_ms;

/* Modal confirmation dialog state */
static bool s_modal_open;
static bool s_modal_yes;
static char s_modal_title[20];
static char s_modal_msg[24];
static ui_modal_cb_t s_modal_cb;

/* Boot splash & self-test state */
static bool s_boot_active;
static uint32_t s_boot_start_ms;
static uint8_t s_self_test_mask;

/* Auto-dim idle tracking */
static uint32_t s_last_activity_ms;
static bool s_is_dimmed;

static void copy_str_trunc(char *dst, size_t cap, const char *src) {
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

void ui_toast_show(const char *msg, uint32_t duration_ms) {
    if (!msg) return;
    copy_str_trunc(s_toast_msg, sizeof(s_toast_msg), msg);
    s_toast_until_ms = hal_millis() + duration_ms;
}

void ui_modal_open(const char *title, const char *msg, ui_modal_cb_t cb) {
    s_modal_open = true;
    s_modal_yes = false; /* Default to NO for safety */
    copy_str_trunc(s_modal_title, sizeof(s_modal_title), title);
    copy_str_trunc(s_modal_msg, sizeof(s_modal_msg), msg);
    s_modal_cb = cb;
}

bool ui_modal_is_open(void) {
    return s_modal_open;
}

bool os_is_booting(void) {
    return s_boot_active;
}

bool os_is_dimmed(void) {
    return s_is_dimmed;
}

void os_init(void) {
    gfx_clear(&s_gfx);
    s_active_app = APP_ID_MENU;
    s_menu_sel = 0;
    s_menu_scroll = 0;
    s_toast_msg[0] = '\0';
    s_toast_until_ms = 0;

    s_modal_open = false;
    s_modal_yes = false;
    s_modal_title[0] = '\0';
    s_modal_msg[0] = '\0';
    s_modal_cb = NULL;

    s_boot_active = true;
    s_boot_start_ms = hal_millis();
    s_self_test_mask = hal_self_test();

    s_last_activity_ms = s_boot_start_ms;
    s_is_dimmed = false;

    app_settings_init();
    app_triage_init();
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

static void render_boot_splash(gfx_t *g, uint32_t now_ms) {
    uint32_t elapsed = now_ms - s_boot_start_ms;
    int pct = (int)((elapsed * 100U) / BOOT_SPLASH_DURATION_MS);
    if (pct > 100) pct = 100;

    /* Top commercial banner */
    gfx_fill_rect(g, 0, 0, HAL_DISPLAY_W, 11, true);
    gfx_draw_str_inv(g, 14, 2, "DUKE FPV OS v0.4");

    /* Stylized quad emblem on left */
    {
        int cx = 22, cy = 29;
        gfx_circle(g, cx, cy, 10, true);
        gfx_line(g, cx - 7, cy - 7, cx + 7, cy + 7, true);
        gfx_line(g, cx - 7, cy + 7, cx + 7, cy - 7, true);
        gfx_fill_circle(g, cx - 8, cy - 8, 2, true);
        gfx_fill_circle(g, cx + 8, cy - 8, 2, true);
        gfx_fill_circle(g, cx - 8, cy + 8, 2, true);
        gfx_fill_circle(g, cx + 8, cy + 8, 2, true);
    }

    /* Hardware self-test checklist revealed progressively */
    gfx_printf(g, 42, 14, "OLED: %s",
               (elapsed >= 120U) ? ((s_self_test_mask & HAL_SELFTEST_OLED) ? "OK" : "FAIL") : "...");
    gfx_printf(g, 42, 23, "ADC : %s",
               (elapsed >= 320U) ? ((s_self_test_mask & HAL_SELFTEST_ADC) ? "OK" : "FAIL") : "...");
    gfx_printf(g, 42, 32, "UART: %s",
               (elapsed >= 520U) ? ((s_self_test_mask & HAL_SELFTEST_UART) ? "OK" : "FAIL") : "...");
    gfx_printf(g, 42, 41, "PWM : %s",
               (elapsed >= 720U) ? ((s_self_test_mask & HAL_SELFTEST_PWM) ? "OK" : "FAIL") : "...");

    gfx_progress_bar(g, 2, 52, 74, 9, pct);
    gfx_draw_str(g, 80, 53, "BK:SKIP");
}

static void render_status_bar(gfx_t *g) {
    uint32_t mv = hal_adc_read_mv();
    uint8_t cells = lipo_detect_cells(mv);
    const char *tag = (s_active_app == APP_ID_MENU) ? "MENU" : kAppTags[s_active_app];
    hal_uart_sniff_t uart;
    const char *bus_tag;

    memset(&uart, 0, sizeof(uart));
    hal_uart_sniff_poll(&uart);
    bus_tag = uart.detected ? "RF" : "--";

    gfx_fill_rect(g, 0, 0, HAL_DISPLAY_W, 9, true);
    gfx_printf_inv(g, 2, 1, "%-4s", tag);
    gfx_vline(g, 28, 1, 7, false);
    gfx_printf_inv(g, 31, 1, "%s", bus_tag);
    if (app_settings_is_muted()) {
        gfx_draw_str_inv(g, 47, 1, "M");
    }
    if (hal_continuity_read_ohm() < 50U) {
        gfx_draw_str_inv(g, 56, 1, "SHORT!");
    } else if (cells > 0U) {
        gfx_printf_inv(g, 64, 1, "%2lu.%01luV %uS",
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
        int y = 12 + i * 11;
        if (idx >= APP_ID_COUNT) break;
        if (idx == s_menu_sel) {
            gfx_fill_round_rect(g, 2, y - 1, 118, 9, true);
            gfx_printf_inv(g, 5, y, "> %-16s", kAppNames[idx]);
        } else {
            gfx_printf(g, 5, y, "  %-16s", kAppNames[idx]);
        }
    }

    /* Right scrollbar */
    gfx_round_rect(g, 123, 11, 4, 43, true);
    {
        int thumb_y = 12 + (s_menu_sel * 33) / (APP_ID_COUNT - 1);
        gfx_fill_rect(g, 124, thumb_y, 2, 8, true);
    }

    gfx_draw_context_strip(g, "U/D:SEL", "ENT:OPEN");
}

static void update_auto_dim(uint32_t now_ms, bool any_input) {
    uint32_t timeout_ms = app_settings_get_dim_ms();
    if (any_input) {
        s_last_activity_ms = now_ms;
        if (s_is_dimmed) {
            s_is_dimmed = false;
            hal_display_set_contrast(app_settings_get_contrast());
        }
        return;
    }
    if (timeout_ms > 0U && !s_is_dimmed && (now_ms - s_last_activity_ms) >= timeout_ms) {
        uint8_t base = app_settings_get_contrast();
        uint8_t dim_val = (uint8_t)(base / 6U);
        if (dim_val < 12U) dim_val = 12U;
        s_is_dimmed = true;
        hal_display_set_contrast(dim_val);
    }
}

void os_tick(uint32_t now_ms) {
    hal_btn_event_t up = hal_btn_poll(HAL_BTN_UP);
    hal_btn_event_t down = hal_btn_poll(HAL_BTN_DOWN);
    hal_btn_event_t enter = hal_btn_poll(HAL_BTN_ENTER);
    hal_btn_event_t back = hal_btn_poll(HAL_BTN_BACK);
    bool any_input = (up != HAL_EVT_NONE || down != HAL_EVT_NONE ||
                      enter != HAL_EVT_NONE || back != HAL_EVT_NONE);

    update_auto_dim(now_ms, any_input);

    /* Boot splash & self-test phase */
    if (s_boot_active) {
        if (back == HAL_EVT_PRESS || (now_ms - s_boot_start_ms) >= BOOT_SPLASH_DURATION_MS) {
            s_boot_active = false;
            if ((s_self_test_mask & 0x0FU) != 0x0FU) {
                ui_toast_show("FAULT", 1200);
            }
        } else {
            gfx_clear(&s_gfx);
            render_boot_splash(&s_gfx, now_ms);
            hal_display_flush(s_gfx.fb);
            return;
        }
    }

    /* Modal confirmation dialog intercepts input when active */
    if (s_modal_open) {
        if (up == HAL_EVT_PRESS || down == HAL_EVT_PRESS) {
            s_modal_yes = !s_modal_yes;
            hal_buzzer_tone(1700, 12);
        } else if (enter == HAL_EVT_PRESS) {
            ui_modal_cb_t cb = s_modal_cb;
            bool ans = s_modal_yes;
            s_modal_open = false;
            s_modal_cb = NULL;
            if (cb) cb(ans);
        } else if (back == HAL_EVT_PRESS) {
            ui_modal_cb_t cb = s_modal_cb;
            s_modal_open = false;
            s_modal_cb = NULL;
            hal_buzzer_tone(1100, 15);
            if (cb) cb(false);
        }
    } else if (s_active_app == APP_ID_MENU) {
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
            case APP_ID_TRIAGE:   app_triage_enter(); break;
            case APP_ID_MSP:      app_msp_enter(); break;
            case APP_ID_CRSF:     app_crsf_enter(); break;
            case APP_ID_PWM:      app_pwm_enter(); break;
            case APP_ID_LIPO:     app_lipo_enter(); break;
            case APP_ID_SNIFFER:  app_sniffer_enter(); break;
            case APP_ID_SETTINGS: app_settings_enter(); break;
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
            case APP_ID_TRIAGE:   app_triage_tick(now_ms, up, down, enter, back); break;
            case APP_ID_MSP:      app_msp_tick(now_ms, up, down, enter, back); break;
            case APP_ID_CRSF:     app_crsf_tick(now_ms, up, down, enter, back); break;
            case APP_ID_PWM:      app_pwm_tick(now_ms, up, down, enter, back); break;
            case APP_ID_LIPO:     app_lipo_tick(now_ms, up, down, enter, back); break;
            case APP_ID_SNIFFER:  app_sniffer_tick(now_ms, up, down, enter, back); break;
            case APP_ID_SETTINGS: app_settings_tick(now_ms, up, down, enter, back); break;
            default: break;
            }
        }
    }

    gfx_clear(&s_gfx);
    render_status_bar(&s_gfx);

    switch (s_active_app) {
    case APP_ID_MENU:     render_main_menu(&s_gfx); break;
    case APP_ID_TRIAGE:   app_triage_render(&s_gfx, now_ms); break;
    case APP_ID_MSP:      app_msp_render(&s_gfx, now_ms); break;
    case APP_ID_CRSF:     app_crsf_render(&s_gfx, now_ms); break;
    case APP_ID_PWM:      app_pwm_render(&s_gfx, now_ms); break;
    case APP_ID_LIPO:     app_lipo_render(&s_gfx, now_ms); break;
    case APP_ID_SNIFFER:  app_sniffer_render(&s_gfx, now_ms); break;
    case APP_ID_SETTINGS: app_settings_render(&s_gfx, now_ms); break;
    default: break;
    }

    if (s_modal_open) {
        gfx_draw_modal(&s_gfx, s_modal_title, s_modal_msg, s_modal_yes);
    }

    if (s_toast_msg[0] != '\0' && now_ms < s_toast_until_ms) {
        gfx_draw_toast(&s_gfx, s_toast_msg);
    }

    hal_display_flush(s_gfx.fb);
}
