#include "mock_drone.h"
#include "../firmware/src/apps/app_msp.h"
#include "../firmware/src/apps/app_crsf.h"
#include <string.h>
#include <math.h>

#define MOCK_RING_SIZE 256

typedef struct {
    uint8_t data[MOCK_RING_SIZE];
    size_t head;
    size_t tail;
} mock_ring_t;

static void ring_push(mock_ring_t *r, const uint8_t *src, size_t len) {
    size_t i;
    for (i = 0; i < len; i++) {
        size_t next = (r->head + 1U) % MOCK_RING_SIZE;
        if (next == r->tail) break;
        r->data[r->head] = src[i];
        r->head = next;
    }
}

static size_t ring_pop(mock_ring_t *r, uint8_t *dst, size_t max_len) {
    size_t n = 0;
    while (n < max_len && r->tail != r->head) {
        dst[n++] = r->data[r->tail];
        r->tail = (r->tail + 1U) % MOCK_RING_SIZE;
    }
    return n;
}

static mock_ring_t s_msp_rx;
static mock_ring_t s_crsf_rx;
static msp_parser_t s_fc_msp_parser;

static uint8_t s_fc_pid[9];
static uint8_t s_fc_vtx_band;
static uint8_t s_fc_vtx_ch;
static uint8_t s_fc_vtx_pwr;
static uint32_t s_vbat_mv;
static bool s_shorted;
static bool s_rssi_fade;
static bool s_sag_mode;
static bool s_i2c_fault;
static uint32_t s_cycles;
static uint16_t s_pwm_us;
static bool s_pwm_en;
static uint32_t s_last_crsf_ms;
static uint32_t s_uart_bytes;
static uint32_t s_tick_now;
static uint32_t s_eeprom_writes;
static mock_scenario_t s_scenario;

#define MOCK_PREFS_CAP 16

typedef struct {
    char key[16];
    uint32_t val;
    bool used;
} mock_pref_entry_t;

static bool s_has_settings;
static hal_settings_t s_nv_settings;
static mock_pref_entry_t s_prefs[MOCK_PREFS_CAP];
static bool s_crsf_enabled;
static bool s_msp_enabled;

void mock_drone_init(void) {
    mock_drone_reset();
}

void mock_drone_reset(void) {
    memset(&s_msp_rx, 0, sizeof(s_msp_rx));
    memset(&s_crsf_rx, 0, sizeof(s_crsf_rx));
    msp_parser_init(&s_fc_msp_parser);

    s_fc_pid[0] = 45; s_fc_pid[1] = 80; s_fc_pid[2] = 30;
    s_fc_pid[3] = 47; s_fc_pid[4] = 84; s_fc_pid[5] = 32;
    s_fc_pid[6] = 45; s_fc_pid[7] = 80; s_fc_pid[8] = 0;

    s_fc_vtx_band = 5; /* Raceband */
    s_fc_vtx_ch = 1;
    s_fc_vtx_pwr = 2;  /* 100mW */

    s_vbat_mv = 15400U; /* 4S @ 3.85V/cell */
    s_shorted = false;
    s_rssi_fade = false;
    s_sag_mode = false;
    s_i2c_fault = false;
    s_cycles = 14U;
    s_pwm_us = 1000U;
    s_pwm_en = false;
    s_last_crsf_ms = 0;
    s_uart_bytes = 0;
    s_tick_now = 0;
    s_eeprom_writes = 0;
    s_has_settings = false;
    memset(&s_nv_settings, 0, sizeof(s_nv_settings));
    memset(s_prefs, 0, sizeof(s_prefs));
    s_crsf_enabled = true;
    s_msp_enabled = true;
    s_scenario = MOCK_SCEN_NOMINAL;
}

static void fc_handle_msp(const msp_frame_t *req) {
    uint8_t resp[MSP_MAX_PAYLOAD + 8];
    uint8_t pay[32];
    size_t n = 0;

    if (req->cmd == MSP_CMD_ATTITUDE) {
        double t = (double)s_tick_now * 0.0018;
        int16_t roll  = (int16_t)(sin(t) * 260.0 + sin(t * 2.3) * 45.0);       /* smooth banked freestyle */
        int16_t pitch = (int16_t)(cos(t * 0.7) * 145.0 + sin(t * 1.6) * 35.0); /* dynamic pitch sweep */
        int16_t yaw   = (int16_t)((s_tick_now / 28U) % 360U);
        pay[0] = (uint8_t)(roll & 0xFF);
        pay[1] = (uint8_t)((roll >> 8) & 0xFF);
        pay[2] = (uint8_t)(pitch & 0xFF);
        pay[3] = (uint8_t)((pitch >> 8) & 0xFF);
        pay[4] = (uint8_t)(yaw & 0xFF);
        pay[5] = (uint8_t)((yaw >> 8) & 0xFF);
        n = msp_encode_v1(resp, sizeof(resp), '>', MSP_CMD_ATTITUDE, pay, 6U);
    } else if (req->cmd == MSP_CMD_PID) {
        n = msp_encode_v1(resp, sizeof(resp), '>', MSP_CMD_PID, s_fc_pid, 9U);
    } else if (req->cmd == MSP_CMD_SET_PID && req->size >= 9U) {
        memcpy(s_fc_pid, req->payload, 9U);
        n = msp_encode_v1(resp, sizeof(resp), '>', MSP_CMD_SET_PID, NULL, 0U);
    } else if (req->cmd == MSP_CMD_VTX_CONFIG) {
        pay[0] = 3; /* SmartAudio */
        pay[1] = s_fc_vtx_band;
        pay[2] = s_fc_vtx_ch;
        pay[3] = s_fc_vtx_pwr;
        n = msp_encode_v1(resp, sizeof(resp), '>', MSP_CMD_VTX_CONFIG, pay, 4U);
    } else if (req->cmd == MSP_CMD_SET_VTX_CONFIG && req->size >= 3U) {
        s_fc_vtx_band = (uint8_t)((req->payload[0] / 8U) + 1U);
        s_fc_vtx_ch   = (uint8_t)((req->payload[0] % 8U) + 1U);
        s_fc_vtx_pwr  = req->payload[2];
        n = msp_encode_v1(resp, sizeof(resp), '>', MSP_CMD_SET_VTX_CONFIG, NULL, 0U);
    } else if (req->cmd == MSP_CMD_EEPROM_WRITE || req->cmd == MSP_CMD_REBOOT) {
        if (req->cmd == MSP_CMD_EEPROM_WRITE) {
            s_eeprom_writes++;
        }
        n = msp_encode_v1(resp, sizeof(resp), '>', req->cmd, NULL, 0U);
    }

    if (n > 0U) {
        ring_push(&s_msp_rx, resp, n);
        s_uart_bytes += (uint32_t)n;
    }
}

static void emit_mock_crsf(uint32_t now_ms) {
    uint16_t ch[16];
    uint8_t frame[32];
    double t = (double)now_ms * 0.0026;
    int i;

    ch[0] = (uint16_t)(1500.0 + sin(t) * 440.0 + cos(t * 2.1) * 40.0);        /* Roll */
    ch[1] = (uint16_t)(1500.0 + cos(t * 0.85) * 410.0 + sin(t * 1.9) * 35.0); /* Pitch */
    ch[2] = (uint16_t)(1460.0 + sin(t * 0.55) * 390.0);                       /* Throttle */
    ch[3] = (uint16_t)(1500.0 + sin(t * 1.25) * 360.0);                       /* Yaw */
    ch[4] = 2000U; /* AUX1 ARM */
    ch[5] = 1500U; /* AUX2 ANGLE */
    ch[6] = 1000U; /* AUX3 BEEPER */
    ch[7] = 1800U; /* AUX4 TURTLE */
    for (i = 8; i < 16; i++) {
        ch[i] = (uint16_t)(1100 + ((i - 8) * 110));
    }

    /* RC Channels frame */
    frame[0] = CRSF_SYNC_BYTE;
    frame[1] = 24U; /* type(1) + payload(22) + crc(1) */
    frame[2] = CRSF_FRAMETYPE_RC_CHANNELS;
    crsf_pack_channels(ch, &frame[3]);
    frame[25] = crsf_crc8(&frame[2], 23U);
    ring_push(&s_crsf_rx, frame, 26U);
    s_uart_bytes += 26U;

    /* Link Stats frame */
    frame[0] = CRSF_SYNC_BYTE;
    frame[1] = 12U; /* type(1) + payload(10) + crc(1) */
    frame[2] = CRSF_FRAMETYPE_LINK_STATS;
    frame[3] = s_rssi_fade ? 98U : 54U;   /* uplink RSSI ant1 (-dBm) */
    frame[4] = s_rssi_fade ? 102U : 58U;  /* uplink RSSI ant2 */
    frame[5] = s_rssi_fade ? 62U : 100U;  /* uplink LQ % */
    frame[6] = (uint8_t)(s_rssi_fade ? (int8_t)(-4) : (int8_t)9); /* SNR */
    frame[7] = 0U;                        /* active antenna */
    frame[8] = 3U;                        /* RF Mode 250Hz */
    frame[9] = 2U;                        /* TX Power 100mW */
    frame[10] = 60U;                      /* downlink RSSI */
    frame[11] = 100U;                     /* downlink LQ */
    frame[12] = 8U;                       /* downlink SNR */
    frame[13] = crsf_crc8(&frame[2], 11U);
    ring_push(&s_crsf_rx, frame, 14U);
    s_uart_bytes += 14U;
}

void mock_drone_tick(uint32_t now_ms) {
    s_tick_now = now_ms;
    if (s_crsf_enabled && ((now_ms - s_last_crsf_ms) >= 40U || s_last_crsf_ms == 0U)) {
        s_last_crsf_ms = now_ms;
        emit_mock_crsf(now_ms);
    }
}

size_t mock_drone_msp_tx(const uint8_t *buf, size_t len) {
    size_t i;
    msp_frame_t frame;
    if (!s_msp_enabled) {
        return len;
    }
    for (i = 0; i < len; i++) {
        if (msp_parse_byte(&s_fc_msp_parser, buf[i], &frame)) {
            fc_handle_msp(&frame);
        }
    }
    return len;
}

size_t mock_drone_msp_rx(uint8_t *buf, size_t max_len) {
    return ring_pop(&s_msp_rx, buf, max_len);
}

size_t mock_drone_crsf_rx(uint8_t *buf, size_t max_len) {
    return ring_pop(&s_crsf_rx, buf, max_len);
}

void mock_drone_set_pwm(uint16_t us, uint16_t freq_hz, bool enabled) {
    (void)freq_hz;
    s_pwm_us = us;
    s_pwm_en = enabled;
}

uint32_t mock_drone_get_vbat_mv(void) {
    if (s_vbat_mv < 2500U) {
        return s_vbat_mv;
    }
    /* Realistic load ripple; heavy punchout sag when s_sag_mode is active */
    {
        double t = (double)s_tick_now * 0.004;
        double amp = s_sag_mode ? 185.0 : 35.0;
        int32_t ripple = (int32_t)(sin(t) * amp + cos(t * 2.3) * (amp * 0.35));
        int32_t v = (int32_t)s_vbat_mv + ripple;
        return (v > 0) ? (uint32_t)v : 0U;
    }
}

uint16_t mock_drone_get_continuity_ohm(void) {
    return s_shorted ? 2U : 9999U;
}

bool mock_drone_i2c_probe(uint8_t addr) {
    if (s_i2c_fault) {
        return false;
    }
    switch (addr) {
    case 0x0D: /* QMC5883L Mag */
    case 0x29: /* VL53L1X ToF */
    case 0x3C: /* SSD1306 OLED */
    case 0x68: /* MPU6050 IMU */
    case 0x6A: /* ICM42688 IMU */
    case 0x76: /* BMP280 Baro */
        return true;
    default:
        return false;
    }
}

void mock_drone_uart_sniff(hal_uart_sniff_t *out) {
    if (!out) return;
    out->baud = 420000U;
    out->bytes_seen = s_uart_bytes;
    out->detected = (s_crsf_enabled || s_msp_enabled);
    strncpy(out->proto, out->detected ? "ELRS CRSF" : "SILENT", sizeof(out->proto) - 1U);
    out->proto[sizeof(out->proto) - 1U] = '\0';
}

uint32_t mock_drone_get_cycles(void) {
    return s_cycles;
}

void mock_drone_set_cycles(uint32_t cycles) {
    s_cycles = cycles;
}

void mock_drone_set_cells(uint8_t cells) {
    if (cells >= 1U && cells <= 6U) {
        s_vbat_mv = (uint32_t)cells * 3850U;
        s_sag_mode = false;
    }
}

void mock_drone_set_vbat_mv(uint32_t mv) {
    s_vbat_mv = mv;
}

void mock_drone_toggle_short(void) {
    s_shorted = !s_shorted;
    s_scenario = s_shorted ? MOCK_SCEN_SHORT : MOCK_SCEN_NOMINAL;
}

void mock_drone_set_short(bool shorted) {
    s_shorted = shorted;
    if (shorted) s_scenario = MOCK_SCEN_SHORT;
}

void mock_drone_toggle_rssi_fade(void) {
    s_rssi_fade = !s_rssi_fade;
    s_scenario = s_rssi_fade ? MOCK_SCEN_RSSI_FADE : MOCK_SCEN_NOMINAL;
}

void mock_drone_set_sag_mode(bool sag_on) {
    s_sag_mode = sag_on;
    if (sag_on) {
        s_vbat_mv = 13600U; /* 4S sagging @ 3.40V/cell */
        s_scenario = MOCK_SCEN_LOW_SAG;
    } else {
        s_vbat_mv = 15400U;
        if (s_scenario == MOCK_SCEN_LOW_SAG) s_scenario = MOCK_SCEN_NOMINAL;
    }
}

void mock_drone_toggle_sag_mode(void) {
    mock_drone_set_sag_mode(!s_sag_mode);
}

void mock_drone_set_i2c_fault(bool fault_on) {
    s_i2c_fault = fault_on;
    if (fault_on) {
        s_scenario = MOCK_SCEN_I2C_FAULT;
    } else if (s_scenario == MOCK_SCEN_I2C_FAULT) {
        s_scenario = MOCK_SCEN_NOMINAL;
    }
}

void mock_drone_toggle_i2c_fault(void) {
    mock_drone_set_i2c_fault(!s_i2c_fault);
}

void mock_drone_set_crsf_enabled(bool enabled) {
    s_crsf_enabled = enabled;
    if (!enabled) {
        memset(&s_crsf_rx, 0, sizeof(s_crsf_rx));
    }
}

void mock_drone_set_msp_enabled(bool enabled) {
    s_msp_enabled = enabled;
    if (!enabled) {
        memset(&s_msp_rx, 0, sizeof(s_msp_rx));
        s_scenario = MOCK_SCEN_FC_SILENT;
    } else if (s_scenario == MOCK_SCEN_FC_SILENT) {
        s_scenario = MOCK_SCEN_NOMINAL;
    }
}

void mock_drone_toggle_msp_enabled(void) {
    mock_drone_set_msp_enabled(!s_msp_enabled);
}

void mock_drone_set_scenario(mock_scenario_t scen) {
    s_shorted = false;
    s_rssi_fade = false;
    s_sag_mode = false;
    s_i2c_fault = false;
    s_crsf_enabled = true;
    s_msp_enabled = true;
    s_vbat_mv = 15400U;
    s_scenario = scen;

    switch (scen) {
    case MOCK_SCEN_LOW_SAG:
        s_sag_mode = true;
        s_vbat_mv = 13600U;
        break;
    case MOCK_SCEN_RSSI_FADE:
        s_rssi_fade = true;
        break;
    case MOCK_SCEN_SHORT:
        s_shorted = true;
        break;
    case MOCK_SCEN_I2C_FAULT:
        s_i2c_fault = true;
        break;
    case MOCK_SCEN_FC_SILENT:
        s_msp_enabled = false;
        memset(&s_msp_rx, 0, sizeof(s_msp_rx));
        break;
    case MOCK_SCEN_NOMINAL:
    default:
        s_scenario = MOCK_SCEN_NOMINAL;
        break;
    }
}

mock_scenario_t mock_drone_get_scenario(void) {
    return s_scenario;
}

const char *mock_drone_get_scenario_name(void) {
    switch (s_scenario) {
    case MOCK_SCEN_LOW_SAG:   return "LOW-SAG";
    case MOCK_SCEN_RSSI_FADE: return "RF-FADE";
    case MOCK_SCEN_SHORT:     return "SHORT!";
    case MOCK_SCEN_I2C_FAULT: return "I2C-FLT";
    case MOCK_SCEN_FC_SILENT: return "FC-SIL";
    case MOCK_SCEN_NOMINAL:
    default:                  return "NOMINAL";
    }
}

uint16_t mock_drone_get_pwm_us(void) {
    return s_pwm_us;
}

bool mock_drone_get_pwm_enabled(void) {
    return s_pwm_en;
}

uint32_t mock_drone_get_eeprom_writes(void) {
    return s_eeprom_writes;
}

bool mock_drone_load_settings(hal_settings_t *out) {
    if (!out || !s_has_settings) return false;
    *out = s_nv_settings;
    return true;
}

void mock_drone_save_settings(const hal_settings_t *in) {
    if (!in) return;
    s_nv_settings = *in;
    s_has_settings = true;
}

bool mock_drone_prefs_load_u32(const char *key, uint32_t *out_val) {
    int i;
    if (!key || !out_val) return false;
    for (i = 0; i < MOCK_PREFS_CAP; i++) {
        if (s_prefs[i].used && strcmp(s_prefs[i].key, key) == 0) {
            *out_val = s_prefs[i].val;
            return true;
        }
    }
    return false;
}

bool mock_drone_prefs_save_u32(const char *key, uint32_t val) {
    int i;
    int free_idx = -1;
    if (!key) return false;
    for (i = 0; i < MOCK_PREFS_CAP; i++) {
        if (s_prefs[i].used && strcmp(s_prefs[i].key, key) == 0) {
            s_prefs[i].val = val;
            return true;
        }
        if (!s_prefs[i].used && free_idx < 0) {
            free_idx = i;
        }
    }
    if (free_idx < 0) return false;
    strncpy(s_prefs[free_idx].key, key, sizeof(s_prefs[free_idx].key) - 1U);
    s_prefs[free_idx].key[sizeof(s_prefs[free_idx].key) - 1U] = '\0';
    s_prefs[free_idx].val = val;
    s_prefs[free_idx].used = true;
    return true;
}
