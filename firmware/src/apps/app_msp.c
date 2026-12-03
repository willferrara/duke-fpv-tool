#include "app_msp.h"
#include "../ui/menu.h"
#include <string.h>

enum {
    MSP_ST_IDLE = 0,
    MSP_ST_M,
    MSP_ST_DIR,
    MSP_ST_SIZE,
    MSP_ST_CMD,
    MSP_ST_PAYLOAD,
    MSP_ST_CRC
};

size_t msp_encode_v1(uint8_t *out, size_t out_cap, uint8_t dir, uint8_t cmd,
                     const uint8_t *payload, uint8_t size) {
    uint8_t crc;
    size_t i;
    if (!out || size > MSP_MAX_PAYLOAD || out_cap < (size_t)size + 6U) {
        return 0;
    }
    out[0] = '$';
    out[1] = 'M';
    out[2] = dir;
    out[3] = size;
    out[4] = cmd;
    crc = (uint8_t)(size ^ cmd);
    for (i = 0; i < size; i++) {
        uint8_t b = payload ? payload[i] : 0U;
        out[5U + i] = b;
        crc ^= b;
    }
    out[5U + size] = crc;
    return (size_t)size + 6U;
}

void msp_parser_init(msp_parser_t *p) {
    memset(p, 0, sizeof(*p));
    p->state = MSP_ST_IDLE;
}

bool msp_parse_byte(msp_parser_t *p, uint8_t b, msp_frame_t *out) {
    switch (p->state) {
    case MSP_ST_IDLE:
        if (b == '$') p->state = MSP_ST_M;
        break;
    case MSP_ST_M:
        p->state = (b == 'M') ? MSP_ST_DIR : MSP_ST_IDLE;
        break;
    case MSP_ST_DIR:
        if (b == '<' || b == '>') {
            p->dir = b;
            p->state = MSP_ST_SIZE;
        } else {
            p->state = MSP_ST_IDLE;
        }
        break;
    case MSP_ST_SIZE:
        if (b > MSP_MAX_PAYLOAD) {
            p->state = MSP_ST_IDLE;
        } else {
            p->size = b;
            p->crc = b;
            p->idx = 0;
            p->state = MSP_ST_CMD;
        }
        break;
    case MSP_ST_CMD:
        p->cmd = b;
        p->crc ^= b;
        p->state = (p->size == 0U) ? MSP_ST_CRC : MSP_ST_PAYLOAD;
        break;
    case MSP_ST_PAYLOAD:
        p->payload[p->idx++] = b;
        p->crc ^= b;
        if (p->idx >= p->size) {
            p->state = MSP_ST_CRC;
        }
        break;
    case MSP_ST_CRC:
        p->state = MSP_ST_IDLE;
        if (b == p->crc && out != NULL) {
            out->dir = p->dir;
            out->cmd = p->cmd;
            out->size = p->size;
            if (p->size > 0U) {
                memcpy(out->payload, p->payload, p->size);
            }
            return true;
        }
        break;
    default:
        p->state = MSP_ST_IDLE;
        break;
    }
    return false;
}

/* ==================== MSP App State ==================== */
typedef enum {
    MSP_VIEW_ATTITUDE = 0,
    MSP_VIEW_PID      = 1,
    MSP_VIEW_PRESETS  = 2,
    MSP_VIEW_VTX      = 3,
    MSP_VIEW_SAVE     = 4,
    MSP_VIEW_COUNT    = 5
} msp_view_t;

static msp_parser_t s_msp_parser_app;
static msp_view_t s_msp_view;
static int16_t s_roll_ddeg;   /* 0.1 deg */
static int16_t s_pitch_ddeg;  /* 0.1 deg */
static int16_t s_yaw_deg;     /* 1 deg */
static uint8_t s_pid[9];      /* R(P,I,D), P(P,I,D), Y(P,I,D) */
static uint8_t s_vtx_band;    /* 1..5: A,B,E,F,R */
static uint8_t s_vtx_ch;      /* 1..8 */
static uint8_t s_vtx_pwr;     /* 1..5: 25,100,200,400,800mW */
static uint8_t s_preset_idx;
static int s_msp_cursor;
static bool s_msp_editing;
static bool s_msp_hold_latched;
static uint32_t s_msp_last_poll_ms;
static uint32_t s_msp_rx_frames;

static void msp_send_req(uint8_t cmd, const uint8_t *payload, uint8_t size) {
    uint8_t buf[MSP_MAX_PAYLOAD + 8];
    size_t n = msp_encode_v1(buf, sizeof(buf), '<', cmd, payload, size);
    if (n > 0U) {
        (void)hal_msp_write(buf, n);
    }
}

static void on_msp_save_confirm(bool confirmed) {
    if (confirmed) {
        msp_send_req(MSP_CMD_EEPROM_WRITE, NULL, 0);
        hal_buzzer_tone(2000, 80);
        ui_toast_show("EEPROM SAVED", 1200);
    }
}

static void on_msp_reboot_confirm(bool confirmed) {
    if (confirmed) {
        msp_send_req(MSP_CMD_REBOOT, NULL, 0);
        hal_buzzer_tone(1200, 120);
        ui_toast_show("FC REBOOTING", 1200);
    }
}

bool app_msp_apply_preset(size_t preset_idx) {
    const fpv_rate_preset_t *p = fpv_rate_preset_get(preset_idx);
    if (!p) {
        return false;
    }
    s_preset_idx = (uint8_t)preset_idx;
    /* Roll PID */
    s_pid[0] = p->pid_p;
    s_pid[1] = p->pid_i;
    s_pid[2] = p->pid_d;
    /* Pitch PID (+2 P, +4 I, +2 D typical quad balance) */
    s_pid[3] = (uint8_t)((p->pid_p + 2U <= 200U) ? (p->pid_p + 2U) : 200U);
    s_pid[4] = (uint8_t)((p->pid_i + 4U <= 200U) ? (p->pid_i + 4U) : 200U);
    s_pid[5] = (uint8_t)((p->pid_d + 2U <= 200U) ? (p->pid_d + 2U) : 200U);
    /* Yaw PID */
    s_pid[6] = p->pid_p;
    s_pid[7] = p->pid_i;
    s_pid[8] = 0U;
    msp_send_req(MSP_CMD_SET_PID, s_pid, 9U);
    return true;
}

uint8_t app_msp_get_preset_idx(void) {
    return s_preset_idx;
}

void app_msp_get_pid(uint8_t out_pid[9]) {
    if (!out_pid) return;
    memcpy(out_pid, s_pid, 9U);
}

void app_msp_init(void) {
    msp_parser_init(&s_msp_parser_app);
    s_msp_view = MSP_VIEW_ATTITUDE;
    s_roll_ddeg = 0;
    s_pitch_ddeg = 0;
    s_yaw_deg = 0;
    s_pid[0] = 45; s_pid[1] = 80; s_pid[2] = 30;
    s_pid[3] = 47; s_pid[4] = 84; s_pid[5] = 32;
    s_pid[6] = 45; s_pid[7] = 80; s_pid[8] = 0;
    s_vtx_band = 5; /* Raceband */
    s_vtx_ch = 1;
    s_vtx_pwr = 2;  /* 100mW */
    s_preset_idx = 1; /* Freestyle default */
    s_msp_cursor = 0;
    s_msp_editing = false;
    s_msp_hold_latched = false;
    s_msp_last_poll_ms = 0;
    s_msp_rx_frames = 0;
}

void app_msp_enter(void) {
    s_msp_view = MSP_VIEW_ATTITUDE;
    s_msp_cursor = 0;
    s_msp_editing = false;
    s_msp_hold_latched = false;
    msp_send_req(MSP_CMD_PID, NULL, 0);
    msp_send_req(MSP_CMD_VTX_CONFIG, NULL, 0);
}

static void msp_handle_frame(const msp_frame_t *f) {
    s_msp_rx_frames++;
    if (f->cmd == MSP_CMD_ATTITUDE && f->size >= 6U) {
        s_roll_ddeg  = (int16_t)((uint16_t)f->payload[0] | ((uint16_t)f->payload[1] << 8));
        s_pitch_ddeg = (int16_t)((uint16_t)f->payload[2] | ((uint16_t)f->payload[3] << 8));
        s_yaw_deg    = (int16_t)((uint16_t)f->payload[4] | ((uint16_t)f->payload[5] << 8));
    } else if (f->cmd == MSP_CMD_PID && f->size >= 9U) {
        memcpy(s_pid, f->payload, 9U);
    } else if (f->cmd == MSP_CMD_VTX_CONFIG && f->size >= 4U) {
        s_vtx_band = (f->payload[1] >= 1U && f->payload[1] <= 5U) ? f->payload[1] : 5U;
        s_vtx_ch   = (f->payload[2] >= 1U && f->payload[2] <= 8U) ? f->payload[2] : 1U;
        s_vtx_pwr  = (f->payload[3] >= 1U && f->payload[3] <= 5U) ? f->payload[3] : 1U;
    }
}

void app_msp_tick(uint32_t now_ms, hal_btn_event_t up, hal_btn_event_t down,
                  hal_btn_event_t enter, hal_btn_event_t back) {
    uint8_t rx[64];
    size_t n, i;
    msp_frame_t frame;
    uint32_t ent_held = hal_btn_held_ms(HAL_BTN_ENTER);

    (void)back;

    if (!hal_btn_is_down(HAL_BTN_ENTER)) {
        s_msp_hold_latched = false;
    }

    if ((now_ms - s_msp_last_poll_ms) >= 100U) {
        s_msp_last_poll_ms = now_ms;
        msp_send_req(MSP_CMD_ATTITUDE, NULL, 0);
    }

    n = hal_msp_read(rx, sizeof(rx));
    for (i = 0; i < n; i++) {
        if (msp_parse_byte(&s_msp_parser_app, rx[i], &frame)) {
            msp_handle_frame(&frame);
        }
    }

    if (s_msp_view == MSP_VIEW_ATTITUDE) {
        if (down == HAL_EVT_PRESS) { s_msp_view = MSP_VIEW_PID; s_msp_cursor = 0; s_msp_editing = false; }
        else if (up == HAL_EVT_PRESS) { s_msp_view = MSP_VIEW_SAVE; s_msp_cursor = 0; s_msp_editing = false; }
        else if (enter == HAL_EVT_PRESS) {
            msp_send_req(MSP_CMD_PID, NULL, 0);
            msp_send_req(MSP_CMD_VTX_CONFIG, NULL, 0);
            ui_toast_show("MSP SYNCED", 900);
        }
    } else if (s_msp_view == MSP_VIEW_PID) {
        if (s_msp_editing) {
            if (up == HAL_EVT_PRESS && s_pid[s_msp_cursor] < 200U) { s_pid[s_msp_cursor]++; }
            if (down == HAL_EVT_PRESS && s_pid[s_msp_cursor] > 0U) { s_pid[s_msp_cursor]--; }
            if (enter == HAL_EVT_PRESS) {
                s_msp_editing = false;
                msp_send_req(MSP_CMD_SET_PID, s_pid, 9U);
                ui_toast_show("PID SENT", 800);
            }
        } else {
            if (down == HAL_EVT_PRESS) {
                if (s_msp_cursor < 8) { s_msp_cursor++; }
                else { s_msp_view = MSP_VIEW_PRESETS; s_msp_cursor = (int)s_preset_idx; }
            } else if (up == HAL_EVT_PRESS) {
                if (s_msp_cursor > 0) { s_msp_cursor--; }
                else { s_msp_view = MSP_VIEW_ATTITUDE; s_msp_cursor = 0; }
            } else if (enter == HAL_EVT_PRESS) {
                s_msp_editing = true;
            }
        }
    } else if (s_msp_view == MSP_VIEW_PRESETS) {
        int cnt = (int)fpv_rate_preset_count();
        if (down == HAL_EVT_PRESS) {
            if (s_msp_cursor + 1 < cnt) {
                s_msp_cursor++;
            } else {
                s_msp_view = MSP_VIEW_VTX;
                s_msp_cursor = 0;
            }
        } else if (up == HAL_EVT_PRESS) {
            if (s_msp_cursor > 0) {
                s_msp_cursor--;
            } else {
                s_msp_view = MSP_VIEW_PID;
                s_msp_cursor = 8;
            }
        } else if (enter == HAL_EVT_PRESS) {
            if (app_msp_apply_preset((size_t)s_msp_cursor)) {
                hal_buzzer_tone(2150, 35);
                ui_toast_show("PRESET APPLIED", 900);
            }
        }
    } else if (s_msp_view == MSP_VIEW_VTX) {
        if (s_msp_editing) {
            if (s_msp_cursor == 0) {
                if (up == HAL_EVT_PRESS) s_vtx_band = (uint8_t)((s_vtx_band % 5U) + 1U);
                if (down == HAL_EVT_PRESS) s_vtx_band = (uint8_t)((s_vtx_band == 1U) ? 5U : (s_vtx_band - 1U));
            } else if (s_msp_cursor == 1) {
                if (up == HAL_EVT_PRESS) s_vtx_ch = (uint8_t)((s_vtx_ch % 8U) + 1U);
                if (down == HAL_EVT_PRESS) s_vtx_ch = (uint8_t)((s_vtx_ch == 1U) ? 8U : (s_vtx_ch - 1U));
            } else {
                if (up == HAL_EVT_PRESS) s_vtx_pwr = (uint8_t)((s_vtx_pwr % 5U) + 1U);
                if (down == HAL_EVT_PRESS) s_vtx_pwr = (uint8_t)((s_vtx_pwr == 1U) ? 5U : (s_vtx_pwr - 1U));
            }
            if (enter == HAL_EVT_PRESS) {
                uint8_t cfg[4];
                cfg[0] = (uint8_t)((s_vtx_band - 1U) * 8U + (s_vtx_ch - 1U));
                cfg[1] = 0U;
                cfg[2] = s_vtx_pwr;
                cfg[3] = 0U;
                msp_send_req(MSP_CMD_SET_VTX_CONFIG, cfg, 4U);
                s_msp_editing = false;
                ui_toast_show("VTX UPDATED", 900);
            }
        } else {
            if (down == HAL_EVT_PRESS) {
                if (s_msp_cursor < 2) s_msp_cursor++;
                else { s_msp_view = MSP_VIEW_SAVE; s_msp_cursor = 0; }
            } else if (up == HAL_EVT_PRESS) {
                if (s_msp_cursor > 0) s_msp_cursor--;
                else {
                    s_msp_view = MSP_VIEW_PRESETS;
                    s_msp_cursor = (int)fpv_rate_preset_count() - 1;
                }
            } else if (enter == HAL_EVT_PRESS) {
                s_msp_editing = true;
            }
        }
    } else if (s_msp_view == MSP_VIEW_SAVE) {
        if (ent_held >= 1200U && !s_msp_hold_latched) {
            s_msp_hold_latched = true;
            if (s_msp_cursor == 0) {
                on_msp_save_confirm(true);
            } else {
                on_msp_reboot_confirm(true);
            }
            return;
        }
        if (down == HAL_EVT_PRESS) {
            if (s_msp_cursor < 1) s_msp_cursor++;
            else { s_msp_view = MSP_VIEW_ATTITUDE; s_msp_cursor = 0; }
        } else if (up == HAL_EVT_PRESS) {
            if (s_msp_cursor > 0) s_msp_cursor--;
            else { s_msp_view = MSP_VIEW_VTX; s_msp_cursor = 2; }
        } else if (enter == HAL_EVT_PRESS) {
            if (s_msp_cursor == 0) {
                ui_modal_open("EEPROM SAVE", "Write FC config?", on_msp_save_confirm);
            } else {
                ui_modal_open("FC REBOOT", "Reboot flightctl?", on_msp_reboot_confirm);
            }
        }
    }
}

void app_msp_render(gfx_t *g, uint32_t now_ms) {
    (void)now_ms;

    if (s_msp_view == MSP_VIEW_ATTITUDE) {
        gfx_draw_badge(g, 2, 11, "HORIZON", false);
        gfx_printf(g, 2, 23, "R:%+4d.%d", s_roll_ddeg / 10, (s_roll_ddeg < 0 ? -s_roll_ddeg : s_roll_ddeg) % 10);
        gfx_printf(g, 2, 33, "P:%+4d.%d", s_pitch_ddeg / 10, (s_pitch_ddeg < 0 ? -s_pitch_ddeg : s_pitch_ddeg) % 10);
        gfx_printf(g, 2, 43, "Y:%4d", s_yaw_deg);

        /* Commercial 2D Artificial Horizon with pitch ladder & roll bank */
        gfx_horizon(g, 66, 11, 60, 42, s_roll_ddeg, s_pitch_ddeg);
        gfx_draw_context_strip(g, "DN:PID", "ENT:SYNC");
    } else if (s_msp_view == MSP_VIEW_PID) {
        static const char *kAxis[3] = {"ROL", "PIT", "YAW"};
        int r;
        gfx_draw_str(g, 2, 11, s_msp_editing ? "PID [EDIT]" : "PID TUNER");
        gfx_draw_str(g, 28, 20, "P    I    D");
        for (r = 0; r < 3; r++) {
            int y = 29 + r * 9;
            int c;
            gfx_draw_str(g, 2, y, kAxis[r]);
            for (c = 0; c < 3; c++) {
                int idx = r * 3 + c;
                int x = 24 + c * 32;
                if (idx == s_msp_cursor) {
                    gfx_printf_inv(g, x, y, "%3u", (unsigned)s_pid[idx]);
                } else {
                    gfx_printf(g, x, y, "%3u", (unsigned)s_pid[idx]);
                }
            }
        }
        gfx_draw_context_strip(g, s_msp_editing ? "U/D:VAL" : "U/D:CELL", s_msp_editing ? "ENT:SEND" : "ENT:EDIT");
    } else if (s_msp_view == MSP_VIEW_PRESETS) {
        const fpv_rate_preset_t *p = fpv_rate_preset_get((size_t)s_msp_cursor);
        gfx_draw_str(g, 2, 11, "RATE/PID PRESET");
        if (p) {
            bool active = (s_msp_cursor == (int)s_preset_idx);
            gfx_draw_badge(g, 2, 21, p->name, true);
            if (active) {
                gfx_draw_badge(g, 74, 21, "ACTIVE", false);
            }
            gfx_printf(g, 2, 33, "MAX:%3ud/s EXP:%2u", (unsigned)p->max_deg_s, (unsigned)p->expo);
            gfx_printf(g, 2, 43, "PID:%2u/%2u/%2u RC:%3u",
                       (unsigned)p->pid_p, (unsigned)p->pid_i,
                       (unsigned)p->pid_d, (unsigned)p->rc_rate);
        }
        gfx_draw_context_strip(g, "U/D:NEXT", "ENT:APPLY");
    } else if (s_msp_view == MSP_VIEW_VTX) {
        uint16_t freq = vtx_band_freq_mhz(s_vtx_band, s_vtx_ch);
        gfx_printf(g, 2, 11, "%s %uMHz",
                   s_msp_editing ? "VTX [ED]" : "MSP VTX ",
                   (unsigned)freq);

        if (s_msp_cursor == 0) gfx_printf_inv(g, 4, 22, "BAND : %s (%-8s)", vtx_band_label(s_vtx_band), vtx_band_name(s_vtx_band));
        else                   gfx_printf(g, 4, 22,     "BAND : %s (%s)", vtx_band_label(s_vtx_band), vtx_band_name(s_vtx_band));

        if (s_msp_cursor == 1) gfx_printf_inv(g, 4, 33, "CHAN : CH%u         ", (unsigned)s_vtx_ch);
        else                   gfx_printf(g, 4, 33,     "CHAN : CH%u", (unsigned)s_vtx_ch);

        if (s_msp_cursor == 2) gfx_printf_inv(g, 4, 44, "POWER: %-6s      ", vtx_power_label(s_vtx_pwr));
        else                   gfx_printf(g, 4, 44,     "POWER: %s", vtx_power_label(s_vtx_pwr));

        gfx_draw_context_strip(g, s_msp_editing ? "U/D:VAL" : "U/D:ROW", s_msp_editing ? "ENT:SET" : "ENT:EDIT");
    } else {
        gfx_draw_str(g, 2, 11, "FC SAVE / REBOOT");
        if (s_msp_cursor == 0) {
            gfx_fill_round_rect(g, 2, 23, 124, 10, true);
            gfx_draw_str_inv(g, 6, 25, "> SAVE TO EEPROM");
        } else {
            gfx_draw_str(g, 6, 25, "  SAVE TO EEPROM");
        }

        if (s_msp_cursor == 1) {
            gfx_fill_round_rect(g, 2, 36, 124, 10, true);
            gfx_draw_str_inv(g, 6, 38, "> REBOOT FLIGHTCTL");
        } else {
            gfx_draw_str(g, 6, 38, "  REBOOT FLIGHTCTL");
        }

        gfx_draw_context_strip(g, "ENT:ASK", "HLD:EXEC");
    }
}
