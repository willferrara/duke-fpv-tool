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
    MSP_VIEW_PID = 1,
    MSP_VIEW_VTX = 2,
    MSP_VIEW_SAVE = 3,
    MSP_VIEW_COUNT = 4
} msp_view_t;

static msp_parser_t s_parser;
static msp_view_t s_view;
static int16_t s_roll_ddeg;   /* 0.1 deg */
static int16_t s_pitch_ddeg;  /* 0.1 deg */
static int16_t s_yaw_deg;     /* 1 deg */
static uint8_t s_pid[9];      /* R(P,I,D), P(P,I,D), Y(P,I,D) */
static uint8_t s_vtx_band;    /* 1..5: A,B,E,F,R */
static uint8_t s_vtx_ch;      /* 1..8 */
static uint8_t s_vtx_pwr;     /* 1..4: 25,100,200,400mW */
static int s_cursor;
static bool s_editing;
static uint32_t s_last_poll_ms;
static uint32_t s_rx_frames;

static void msp_send_req(uint8_t cmd, const uint8_t *payload, uint8_t size) {
    uint8_t buf[MSP_MAX_PAYLOAD + 8];
    size_t n = msp_encode_v1(buf, sizeof(buf), '<', cmd, payload, size);
    if (n > 0U) {
        (void)hal_msp_write(buf, n);
    }
}

void app_msp_init(void) {
    msp_parser_init(&s_parser);
    s_view = MSP_VIEW_ATTITUDE;
    s_roll_ddeg = 0;
    s_pitch_ddeg = 0;
    s_yaw_deg = 0;
    s_pid[0] = 45; s_pid[1] = 80; s_pid[2] = 30;
    s_pid[3] = 47; s_pid[4] = 84; s_pid[5] = 32;
    s_pid[6] = 45; s_pid[7] = 80; s_pid[8] = 0;
    s_vtx_band = 5; /* Raceband */
    s_vtx_ch = 1;
    s_vtx_pwr = 2;  /* 100mW */
    s_cursor = 0;
    s_editing = false;
    s_last_poll_ms = 0;
    s_rx_frames = 0;
}

void app_msp_enter(void) {
    s_cursor = 0;
    s_editing = false;
    msp_send_req(MSP_CMD_PID, NULL, 0);
    msp_send_req(MSP_CMD_VTX_CONFIG, NULL, 0);
}

static void msp_handle_frame(const msp_frame_t *f) {
    s_rx_frames++;
    if (f->cmd == MSP_CMD_ATTITUDE && f->size >= 6U) {
        s_roll_ddeg  = (int16_t)((uint16_t)f->payload[0] | ((uint16_t)f->payload[1] << 8));
        s_pitch_ddeg = (int16_t)((uint16_t)f->payload[2] | ((uint16_t)f->payload[3] << 8));
        s_yaw_deg    = (int16_t)((uint16_t)f->payload[4] | ((uint16_t)f->payload[5] << 8));
    } else if (f->cmd == MSP_CMD_PID && f->size >= 9U) {
        memcpy(s_pid, f->payload, 9U);
    } else if (f->cmd == MSP_CMD_VTX_CONFIG && f->size >= 4U) {
        s_vtx_band = (f->payload[1] >= 1U && f->payload[1] <= 5U) ? f->payload[1] : 5U;
        s_vtx_ch   = (f->payload[2] >= 1U && f->payload[2] <= 8U) ? f->payload[2] : 1U;
        s_vtx_pwr  = (f->payload[3] >= 1U && f->payload[3] <= 4U) ? f->payload[3] : 1U;
    }
}

void app_msp_tick(uint32_t now_ms, hal_btn_event_t up, hal_btn_event_t down,
                  hal_btn_event_t enter, hal_btn_event_t back) {
    uint8_t rx[64];
    size_t n, i;
    msp_frame_t frame;

    (void)back;

    if ((now_ms - s_last_poll_ms) >= 100U) {
        s_last_poll_ms = now_ms;
        msp_send_req(MSP_CMD_ATTITUDE, NULL, 0);
    }

    n = hal_msp_read(rx, sizeof(rx));
    for (i = 0; i < n; i++) {
        if (msp_parse_byte(&s_parser, rx[i], &frame)) {
            msp_handle_frame(&frame);
        }
    }

    if (s_view == MSP_VIEW_ATTITUDE) {
        if (down == HAL_EVT_PRESS) { s_view = MSP_VIEW_PID; s_cursor = 0; s_editing = false; }
        else if (up == HAL_EVT_PRESS) { s_view = MSP_VIEW_SAVE; s_cursor = 0; s_editing = false; }
        else if (enter == HAL_EVT_PRESS) {
            msp_send_req(MSP_CMD_PID, NULL, 0);
            msp_send_req(MSP_CMD_VTX_CONFIG, NULL, 0);
            ui_toast_show("MSP SYNCED", 900);
        }
    } else if (s_view == MSP_VIEW_PID) {
        if (s_editing) {
            if (up == HAL_EVT_PRESS && s_pid[s_cursor] < 200U) { s_pid[s_cursor]++; }
            if (down == HAL_EVT_PRESS && s_pid[s_cursor] > 0U) { s_pid[s_cursor]--; }
            if (enter == HAL_EVT_PRESS) {
                s_editing = false;
                msp_send_req(MSP_CMD_SET_PID, s_pid, 9U);
                ui_toast_show("PID SENT", 800);
            }
        } else {
            if (down == HAL_EVT_PRESS) {
                if (s_cursor < 8) { s_cursor++; }
                else { s_view = MSP_VIEW_VTX; s_cursor = 0; }
            } else if (up == HAL_EVT_PRESS) {
                if (s_cursor > 0) { s_cursor--; }
                else { s_view = MSP_VIEW_ATTITUDE; s_cursor = 0; }
            } else if (enter == HAL_EVT_PRESS) {
                s_editing = true;
            }
        }
    } else if (s_view == MSP_VIEW_VTX) {
        if (s_editing) {
            if (s_cursor == 0) {
                if (up == HAL_EVT_PRESS) s_vtx_band = (uint8_t)((s_vtx_band % 5U) + 1U);
                if (down == HAL_EVT_PRESS) s_vtx_band = (uint8_t)((s_vtx_band == 1U) ? 5U : (s_vtx_band - 1U));
            } else if (s_cursor == 1) {
                if (up == HAL_EVT_PRESS) s_vtx_ch = (uint8_t)((s_vtx_ch % 8U) + 1U);
                if (down == HAL_EVT_PRESS) s_vtx_ch = (uint8_t)((s_vtx_ch == 1U) ? 8U : (s_vtx_ch - 1U));
            } else {
                if (up == HAL_EVT_PRESS) s_vtx_pwr = (uint8_t)((s_vtx_pwr % 4U) + 1U);
                if (down == HAL_EVT_PRESS) s_vtx_pwr = (uint8_t)((s_vtx_pwr == 1U) ? 4U : (s_vtx_pwr - 1U));
            }
            if (enter == HAL_EVT_PRESS) {
                uint8_t cfg[4];
                cfg[0] = (uint8_t)((s_vtx_band - 1U) * 8U + (s_vtx_ch - 1U));
                cfg[1] = 0U;
                cfg[2] = s_vtx_pwr;
                cfg[3] = 0U;
                msp_send_req(MSP_CMD_SET_VTX_CONFIG, cfg, 4U);
                s_editing = false;
                ui_toast_show("VTX UPDATED", 900);
            }
        } else {
            if (down == HAL_EVT_PRESS) {
                if (s_cursor < 2) s_cursor++;
                else { s_view = MSP_VIEW_SAVE; s_cursor = 0; }
            } else if (up == HAL_EVT_PRESS) {
                if (s_cursor > 0) s_cursor--;
                else { s_view = MSP_VIEW_PID; s_cursor = 8; }
            } else if (enter == HAL_EVT_PRESS) {
                s_editing = true;
            }
        }
    } else if (s_view == MSP_VIEW_SAVE) {
        if (down == HAL_EVT_PRESS) {
            if (s_cursor < 1) s_cursor++;
            else { s_view = MSP_VIEW_ATTITUDE; s_cursor = 0; }
        } else if (up == HAL_EVT_PRESS) {
            if (s_cursor > 0) s_cursor--;
            else { s_view = MSP_VIEW_VTX; s_cursor = 2; }
        } else if (enter == HAL_EVT_HOLD || enter == HAL_EVT_PRESS) {
            if (s_cursor == 0) {
                msp_send_req(MSP_CMD_EEPROM_WRITE, NULL, 0);
                hal_buzzer_tone(2000, 80);
                ui_toast_show("EEPROM SAVED", 1200);
            } else {
                msp_send_req(MSP_CMD_REBOOT, NULL, 0);
                hal_buzzer_tone(1200, 120);
                ui_toast_show("FC REBOOTING", 1200);
            }
        }
    }
}

void app_msp_render(gfx_t *g, uint32_t now_ms) {
    static const char kBands[] = " ABEFR";
    static const uint16_t kPwrMw[5] = {0, 25, 100, 200, 400};
    (void)now_ms;

    if (s_view == MSP_VIEW_ATTITUDE) {
        int cx = 96, cy = 35;
        int dy = (int)(s_pitch_ddeg / 25);
        int tilt = (int)(s_roll_ddeg / 30);
        if (dy > 14) dy = 14;
        if (dy < -14) dy = -14;
        if (tilt > 14) tilt = 14;
        if (tilt < -14) tilt = -14;

        gfx_draw_str(g, 2, 12, "MSP GYRO / ATT");
        gfx_printf(g, 2, 23, "R:%+4d.%d", s_roll_ddeg / 10, (s_roll_ddeg < 0 ? -s_roll_ddeg : s_roll_ddeg) % 10);
        gfx_printf(g, 2, 33, "P:%+4d.%d", s_pitch_ddeg / 10, (s_pitch_ddeg < 0 ? -s_pitch_ddeg : s_pitch_ddeg) % 10);
        gfx_printf(g, 2, 43, "Y:%4d deg", s_yaw_deg);
        gfx_printf(g, 2, 54, "RX:%lu  DN>PID", (unsigned long)s_rx_frames);

        /* Mini artificial horizon box */
        gfx_rect(g, 74, 15, 48, 40, true);
        gfx_line(g, cx - 18, cy + dy - tilt, cx + 18, cy + dy + tilt, true);
        gfx_hline(g, cx - 4, cy, 9, true);
        gfx_vline(g, cx, cy - 2, 5, true);
    } else if (s_view == MSP_VIEW_PID) {
        static const char *kAxis[3] = {"ROL", "PIT", "YAW"};
        int r;
        gfx_draw_str(g, 2, 12, s_editing ? "MSP PID [EDIT]" : "MSP PID TUNER");
        gfx_draw_str(g, 28, 22, "P    I    D");
        for (r = 0; r < 3; r++) {
            int y = 31 + r * 10;
            int c;
            gfx_draw_str(g, 2, y, kAxis[r]);
            for (c = 0; c < 3; c++) {
                int idx = r * 3 + c;
                int x = 24 + c * 32;
                if (idx == s_cursor) {
                    gfx_printf_inv(g, x, y, "%3u", (unsigned)s_pid[idx]);
                } else {
                    gfx_printf(g, x, y, "%3u", (unsigned)s_pid[idx]);
                }
            }
        }
    } else if (s_view == MSP_VIEW_VTX) {
        char band_c = (s_vtx_band >= 1U && s_vtx_band <= 5U) ? kBands[s_vtx_band] : 'R';
        uint16_t pwr = (s_vtx_pwr >= 1U && s_vtx_pwr <= 4U) ? kPwrMw[s_vtx_pwr] : 25U;
        gfx_draw_str(g, 2, 12, s_editing ? "MSP VTX [EDIT]" : "MSP VTX CONFIG");

        if (s_cursor == 0) gfx_printf_inv(g, 4, 24, "BAND : %c      ", band_c);
        else               gfx_printf(g, 4, 24,     "BAND : %c", band_c);

        if (s_cursor == 1) gfx_printf_inv(g, 4, 35, "CHAN : %u      ", (unsigned)s_vtx_ch);
        else               gfx_printf(g, 4, 35,     "CHAN : %u", (unsigned)s_vtx_ch);

        if (s_cursor == 2) gfx_printf_inv(g, 4, 46, "POWER: %umW   ", (unsigned)pwr);
        else               gfx_printf(g, 4, 46,     "POWER: %umW", (unsigned)pwr);
    } else {
        gfx_draw_str(g, 2, 12, "MSP SAVE / REBOOT");
        if (s_cursor == 0) gfx_draw_str_inv(g, 4, 26, "> SAVE TO EEPROM  ");
        else               gfx_draw_str(g, 4, 26,     "  SAVE TO EEPROM  ");

        if (s_cursor == 1) gfx_draw_str_inv(g, 4, 38, "> REBOOT FLIGHTCTL");
        else               gfx_draw_str(g, 4, 38,     "  REBOOT FLIGHTCTL");

        gfx_draw_str(g, 4, 53, "ENT:CONFIRM  UP/DN");
    }
}
