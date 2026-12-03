#include "app_settings.h"
#include "../ui/menu.h"
#include <stdio.h>

enum {
    SET_ITEM_CONTRAST = 0,
    SET_ITEM_FLIP     = 1,
    SET_ITEM_MUTE     = 2,
    SET_ITEM_AUTODIM  = 3,
    SET_ITEM_RESET    = 4,
    SET_ITEM_COUNT    = 5
};

static const uint32_t kAutoDimMs[4] = { 0U, 30000U, 60000U, 120000U };
static const char *kAutoDimLabels[4] = { "OFF", "30s", "60s", "120s" };

static hal_settings_t s_cfg;
static int s_set_cursor;
static int s_set_scroll;
static bool s_editing_contrast;
static bool s_set_hold_latched;

static void settings_apply_hal(void) {
    hal_display_set_contrast(s_cfg.contrast);
    hal_display_set_flip(s_cfg.flip_180 != 0U);
    hal_buzzer_set_muted(s_cfg.buzzer_mute != 0U);
}

#define SETTINGS_PREFS_VERSION 3U

static void settings_save(void) {
    hal_prefs_save_u32("cfg_v",   SETTINGS_PREFS_VERSION);
    hal_prefs_save_u32("cfg_ctr", (uint32_t)s_cfg.contrast);
    hal_prefs_save_u32("cfg_flp", (uint32_t)s_cfg.flip_180);
    hal_prefs_save_u32("cfg_mut", (uint32_t)s_cfg.buzzer_mute);
    hal_prefs_save_u32("cfg_dim", (uint32_t)s_cfg.auto_dim_idx);
    hal_nv_save_settings(&s_cfg);
}

static void on_reset_confirm(bool confirmed) {
    if (confirmed) {
        app_settings_reset_defaults();
        ui_toast_show("SAVED", 1000);
        hal_buzzer_tone(2000, 50);
    }
}

void app_settings_reset_defaults(void) {
    s_cfg.contrast = SETTINGS_DEFAULT_CONTRAST;
    s_cfg.flip_180 = SETTINGS_DEFAULT_FLIP;
    s_cfg.buzzer_mute = SETTINGS_DEFAULT_MUTE;
    s_cfg.auto_dim_idx = SETTINGS_DEFAULT_DIM_IDX;
    settings_apply_hal();
    settings_save();
}

void app_settings_init(void) {
    hal_settings_t loaded;
    uint32_t ver = 0U;
    uint32_t val = 0U;
    s_set_cursor = 0;
    s_set_scroll = 0;
    s_editing_contrast = false;
    s_set_hold_latched = false;

    if (hal_prefs_load_u32("cfg_v", &ver) && ver == SETTINGS_PREFS_VERSION) {
        s_cfg.contrast = hal_prefs_load_u32("cfg_ctr", &val)
                             ? (uint8_t)(val & 0xFFU) : SETTINGS_DEFAULT_CONTRAST;
        s_cfg.flip_180 = (hal_prefs_load_u32("cfg_flp", &val) && val != 0U) ? 1U : 0U;
        s_cfg.buzzer_mute = (hal_prefs_load_u32("cfg_mut", &val) && val != 0U) ? 1U : 0U;
        s_cfg.auto_dim_idx = (hal_prefs_load_u32("cfg_dim", &val) && val <= 3U)
                                 ? (uint8_t)val : SETTINGS_DEFAULT_DIM_IDX;
    } else if (hal_nv_load_settings(&loaded)) {
        s_cfg = loaded;
        if (s_cfg.auto_dim_idx > 3U) {
            s_cfg.auto_dim_idx = SETTINGS_DEFAULT_DIM_IDX;
        }
        s_cfg.flip_180 = s_cfg.flip_180 ? 1U : 0U;
        s_cfg.buzzer_mute = s_cfg.buzzer_mute ? 1U : 0U;
    } else {
        s_cfg.contrast = SETTINGS_DEFAULT_CONTRAST;
        s_cfg.flip_180 = SETTINGS_DEFAULT_FLIP;
        s_cfg.buzzer_mute = SETTINGS_DEFAULT_MUTE;
        s_cfg.auto_dim_idx = SETTINGS_DEFAULT_DIM_IDX;
    }
    settings_apply_hal();
}

void app_settings_enter(void) {
    s_set_cursor = 0;
    s_set_scroll = 0;
    s_editing_contrast = false;
    s_set_hold_latched = false;
}

uint8_t app_settings_get_contrast(void) {
    return s_cfg.contrast;
}

bool app_settings_is_flipped(void) {
    return s_cfg.flip_180 != 0U;
}

bool app_settings_is_muted(void) {
    return s_cfg.buzzer_mute != 0U;
}

uint8_t app_settings_get_dim_idx(void) {
    return s_cfg.auto_dim_idx;
}

uint32_t app_settings_get_dim_ms(void) {
    return (s_cfg.auto_dim_idx < 4U) ? kAutoDimMs[s_cfg.auto_dim_idx] : 60000U;
}

void app_settings_tick(uint32_t now_ms, hal_btn_event_t up, hal_btn_event_t down,
                       hal_btn_event_t enter, hal_btn_event_t back) {
    uint32_t ent_held = hal_btn_held_ms(HAL_BTN_ENTER);
    (void)now_ms;
    (void)back;

    if (!hal_btn_is_down(HAL_BTN_ENTER)) {
        s_set_hold_latched = false;
    }

    if (s_editing_contrast) {
        if (up == HAL_EVT_PRESS) {
            int next = (int)s_cfg.contrast + 15;
            if (next > 255) next = 255;
            s_cfg.contrast = (uint8_t)next;
            hal_display_set_contrast(s_cfg.contrast);
        } else if (down == HAL_EVT_PRESS) {
            int next = (int)s_cfg.contrast - 15;
            if (next < 0) next = 0;
            s_cfg.contrast = (uint8_t)next;
            hal_display_set_contrast(s_cfg.contrast);
        } else if (enter == HAL_EVT_PRESS) {
            s_editing_contrast = false;
            settings_save();
            ui_toast_show("SAVED", 800);
            hal_buzzer_tone(2100, 20);
        }
        return;
    }

    if (s_set_cursor == SET_ITEM_RESET && ent_held >= 1200U && !s_set_hold_latched) {
        s_set_hold_latched = true;
        on_reset_confirm(true);
        return;
    }

    if (up == HAL_EVT_PRESS) {
        s_set_cursor = (s_set_cursor + SET_ITEM_COUNT - 1) % SET_ITEM_COUNT;
        hal_buzzer_tone(1800, 12);
    } else if (down == HAL_EVT_PRESS) {
        s_set_cursor = (s_set_cursor + 1) % SET_ITEM_COUNT;
        hal_buzzer_tone(1600, 12);
    } else if (enter == HAL_EVT_PRESS) {
        switch (s_set_cursor) {
        case SET_ITEM_CONTRAST:
            s_editing_contrast = true;
            break;
        case SET_ITEM_FLIP:
            s_cfg.flip_180 = s_cfg.flip_180 ? 0U : 1U;
            hal_display_set_flip(s_cfg.flip_180 != 0U);
            settings_save();
            ui_toast_show("SAVED", 800);
            hal_buzzer_tone(2000, 20);
            break;
        case SET_ITEM_MUTE:
            s_cfg.buzzer_mute = s_cfg.buzzer_mute ? 0U : 1U;
            hal_buzzer_set_muted(s_cfg.buzzer_mute != 0U);
            settings_save();
            if (s_cfg.buzzer_mute) {
                ui_toast_show("MUTED", 900);
            } else {
                hal_buzzer_tone(2200, 30);
                ui_toast_show("SAVED", 800);
            }
            break;
        case SET_ITEM_AUTODIM:
            s_cfg.auto_dim_idx = (uint8_t)((s_cfg.auto_dim_idx + 1U) % 4U);
            settings_save();
            ui_toast_show("SAVED", 800);
            hal_buzzer_tone(2000, 20);
            break;
        case SET_ITEM_RESET:
            ui_modal_open("RESET DEFAULTS", "Restore config?", on_reset_confirm);
            break;
        default:
            break;
        }
    }
}

void app_settings_render(gfx_t *g, uint32_t now_ms) {
    int i;
    const int visible = 4;
    (void)now_ms;

    if (s_set_cursor < s_set_scroll) {
        s_set_scroll = s_set_cursor;
    } else if (s_set_cursor >= s_set_scroll + visible) {
        s_set_scroll = s_set_cursor - visible + 1;
    }

    for (i = 0; i < visible; i++) {
        int idx = s_set_scroll + i;
        int y = 12 + i * 11;
        char line[24];
        if (idx >= SET_ITEM_COUNT) break;

        switch (idx) {
        case SET_ITEM_CONTRAST:
            if (s_editing_contrast) {
                gfx_fill_round_rect(g, 2, y - 1, 118, 9, true);
                gfx_printf_inv(g, 4, y, "Contrast:[%3u]    ", (unsigned)s_cfg.contrast);
                continue;
            }
            snprintf(line, sizeof(line), "Contrast : %3u", (unsigned)s_cfg.contrast);
            break;
        case SET_ITEM_FLIP:
            snprintf(line, sizeof(line), "Flip 180 : %s", s_cfg.flip_180 ? "ON" : "OFF");
            break;
        case SET_ITEM_MUTE:
            snprintf(line, sizeof(line), "Buzzer   : %s", s_cfg.buzzer_mute ? "MUTED" : "ON");
            break;
        case SET_ITEM_AUTODIM:
            snprintf(line, sizeof(line), "Auto-Dim : %s", kAutoDimLabels[s_cfg.auto_dim_idx & 3U]);
            break;
        case SET_ITEM_RESET:
            snprintf(line, sizeof(line), "Reset Defaults...");
            break;
        default:
            line[0] = '\0';
            break;
        }

        if (idx == s_set_cursor) {
            gfx_fill_round_rect(g, 2, y - 1, 118, 9, true);
            gfx_printf_inv(g, 4, y, ">%-18s", line);
        } else {
            gfx_printf(g, 4, y, " %-18s", line);
        }
    }

    /* Right scrollbar */
    gfx_round_rect(g, 123, 11, 4, 43, true);
    {
        int thumb_y = 12 + (s_set_cursor * 33) / (SET_ITEM_COUNT - 1);
        gfx_fill_rect(g, 124, thumb_y, 2, 8, true);
    }

    if (s_editing_contrast) {
        gfx_draw_context_strip(g, "U/D:ADJ", "ENT:SAVE");
    } else if (s_set_cursor == SET_ITEM_RESET) {
        gfx_draw_context_strip(g, "ENT:ASK", "HLD:RESET");
    } else {
        gfx_draw_context_strip(g, "ENT:TOGGLE", "BK:MENU");
    }
}
