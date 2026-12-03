#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

#include "../firmware/src/hal/hal.h"
#include "../firmware/src/profiles/i2c_devices.h"
#include "../firmware/src/profiles/msp_crsf_defs.h"
#include "../firmware/src/ui/gfx.h"
#include "../firmware/src/ui/menu.h"
#include "../firmware/src/apps/app_triage.h"
#include "../firmware/src/apps/app_msp.h"
#include "../firmware/src/apps/app_crsf.h"
#include "../firmware/src/apps/app_pwm.h"
#include "../firmware/src/apps/app_lipo.h"
#include "../firmware/src/apps/app_sniffer.h"
#include "../firmware/src/apps/app_settings.h"
#include "mock_drone.h"

/* ==================== Headless Test HAL ==================== */
static uint32_t s_now_ms = 0;
static bool s_btn_down[HAL_BTN_COUNT];
static uint32_t s_btn_start[HAL_BTN_COUNT];
static hal_btn_event_t s_btn_evt[HAL_BTN_COUNT];
static uint8_t s_last_fb[HAL_FB_SIZE];
static uint8_t s_hal_contrast = 200U;
static bool s_hal_flipped = false;
static bool s_hal_muted = false;
static uint32_t s_buzzer_tones = 0;
static int s_tests_run = 0;
static int s_tests_failed = 0;

uint32_t hal_millis(void) { return s_now_ms; }
void hal_display_flush(const uint8_t *fb) { memcpy(s_last_fb, fb, HAL_FB_SIZE); }
void hal_display_set_contrast(uint8_t contrast) { s_hal_contrast = contrast; }
void hal_display_set_flip(bool flipped) { s_hal_flipped = flipped; }

hal_btn_event_t hal_btn_poll(hal_btn_id_t btn) {
    hal_btn_event_t ev = s_btn_evt[btn];
    s_btn_evt[btn] = HAL_EVT_NONE;
    return ev;
}

bool hal_btn_is_down(hal_btn_id_t btn) { return s_btn_down[btn]; }

uint32_t hal_btn_held_ms(hal_btn_id_t btn) {
    return s_btn_down[btn] ? (s_now_ms - s_btn_start[btn]) : 0U;
}

void hal_buzzer_tone(uint16_t freq_hz, uint16_t duration_ms) {
    (void)duration_ms;
    if (!s_hal_muted && freq_hz > 0U) {
        s_buzzer_tones++;
    }
}
void hal_buzzer_stop(void) {}
void hal_buzzer_set_muted(bool muted) { s_hal_muted = muted; }
bool hal_buzzer_is_muted(void) { return s_hal_muted; }

size_t hal_msp_write(const uint8_t *buf, size_t len) { return mock_drone_msp_tx(buf, len); }
size_t hal_msp_read(uint8_t *buf, size_t max_len) { return mock_drone_msp_rx(buf, max_len); }
size_t hal_crsf_read(uint8_t *buf, size_t max_len) { return mock_drone_crsf_rx(buf, max_len); }
void hal_pwm_set_us(uint16_t us, uint16_t freq_hz, bool enabled) { mock_drone_set_pwm(us, freq_hz, enabled); }
uint32_t hal_adc_read_mv(void) { return mock_drone_get_vbat_mv(); }
uint16_t hal_continuity_read_ohm(void) { return mock_drone_get_continuity_ohm(); }
bool hal_i2c_probe(uint8_t addr) { return mock_drone_i2c_probe(addr); }
void hal_uart_sniff_poll(hal_uart_sniff_t *out) { mock_drone_uart_sniff(out); }
uint32_t hal_nv_get_cycles(void) { return mock_drone_get_cycles(); }
void hal_nv_set_cycles(uint32_t cycles) { mock_drone_set_cycles(cycles); }

uint8_t hal_self_test(void) {
    return (uint8_t)(HAL_SELFTEST_OLED | HAL_SELFTEST_ADC | HAL_SELFTEST_UART | HAL_SELFTEST_PWM);
}

bool hal_nv_load_settings(hal_settings_t *out) { return mock_drone_load_settings(out); }
void hal_nv_save_settings(const hal_settings_t *in) { mock_drone_save_settings(in); }
bool hal_prefs_load_u32(const char *key, uint32_t *out_val) { return mock_drone_prefs_load_u32(key, out_val); }
bool hal_prefs_save_u32(const char *key, uint32_t val) { return mock_drone_prefs_save_u32(key, val); }

/* ==================== Test Helpers ==================== */
#define CHECK(cond, msg) do { \
    s_tests_run++; \
    if (!(cond)) { \
        fprintf(stderr, "[FAIL] %s\n", msg); \
        s_tests_failed++; \
    } else { \
        printf("[PASS] %s\n", msg); \
    } \
} while (0)

static void step_frames(int count, uint32_t dt_ms) {
    int i;
    for (i = 0; i < count; i++) {
        s_now_ms += dt_ms;
        mock_drone_tick(s_now_ms);
        os_tick(s_now_ms);
    }
}

static void press_btn(hal_btn_id_t btn) {
    s_btn_down[btn] = true;
    s_btn_start[btn] = s_now_ms;
    s_btn_evt[btn] = HAL_EVT_PRESS;
    step_frames(1, 20);
    s_btn_down[btn] = false;
    step_frames(2, 20);
}

static void hold_btn(hal_btn_id_t btn, uint32_t hold_ms) {
    uint32_t elapsed = 0;
    s_btn_down[btn] = true;
    s_btn_start[btn] = s_now_ms;
    s_btn_evt[btn] = HAL_EVT_PRESS;
    step_frames(1, 20);
    elapsed += 20;
    while (elapsed < hold_ms) {
        if (elapsed >= 600U && elapsed < 650U) {
            s_btn_evt[btn] = HAL_EVT_HOLD;
        }
        step_frames(1, 50);
        elapsed += 50;
    }
    s_btn_down[btn] = false;
    step_frames(2, 20);
}

static void save_snapshot(const char *name) {
    char path_pbm[128];
    char path_txt[128];
    const gfx_t *g = os_get_gfx();
    FILE *fp;
    int x, y;

    snprintf(path_pbm, sizeof(path_pbm), "build/frames/%s.pbm", name);
    fp = fopen(path_pbm, "wb");
    if (fp) {
        fprintf(fp, "P1\n%d %d\n", HAL_DISPLAY_W, HAL_DISPLAY_H);
        for (y = 0; y < HAL_DISPLAY_H; y++) {
            for (x = 0; x < HAL_DISPLAY_W; x++) {
                fputc(gfx_get_pixel(g, x, y) ? '1' : '0', fp);
                fputc((x == HAL_DISPLAY_W - 1) ? '\n' : ' ', fp);
            }
        }
        fclose(fp);
    }

    snprintf(path_txt, sizeof(path_txt), "build/frames/%s.txt", name);
    fp = fopen(path_txt, "wb");
    if (fp) {
        for (y = 0; y < HAL_DISPLAY_H; y++) {
            for (x = 0; x < HAL_DISPLAY_W; x++) {
                fputc(gfx_get_pixel(g, x, y) ? '#' : '.', fp);
            }
            fputc('\n', fp);
        }
        fclose(fp);
    }
}

static int count_lit_pixels_gfx(const gfx_t *g) {
    int x, y, lit = 0;
    for (y = 0; y < HAL_DISPLAY_H; y++) {
        for (x = 0; x < HAL_DISPLAY_W; x++) {
            if (gfx_get_pixel(g, x, y)) lit++;
        }
    }
    return lit;
}

static int count_lit_pixels(void) {
    return count_lit_pixels_gfx(os_get_gfx());
}

/* ==================== Unit Tests ==================== */
static void test_gfx_primitives(void) {
    gfx_t g;
    gfx_wave_t wave;
    int i;

    /* Circle & filled circle */
    gfx_clear(&g);
    gfx_circle(&g, 32, 32, 10, true);
    CHECK(gfx_get_pixel(&g, 42, 32) && gfx_get_pixel(&g, 22, 32) && !gfx_get_pixel(&g, 32, 32),
          "gfx_circle draws hollow ring");

    gfx_fill_circle(&g, 32, 32, 5, true);
    CHECK(gfx_get_pixel(&g, 32, 32) && gfx_get_pixel(&g, 35, 32),
          "gfx_fill_circle fills interior");

    /* Dual-stick box */
    gfx_clear(&g);
    gfx_stick_box(&g, 4, 4, 36, 1500, 1500, "T/Y");
    CHECK(count_lit_pixels_gfx(&g) > 80, "gfx_stick_box renders gimbal & label");

    /* Artificial horizon */
    gfx_clear(&g);
    gfx_horizon(&g, 30, 8, 64, 44, 150, -80);
    CHECK(count_lit_pixels_gfx(&g) > 150, "gfx_horizon renders pitched/rolled horizon");

    /* Rolling ring-buffer waveform (push > GFX_WAVE_CAP to verify wraparound) */
    gfx_wave_init(&wave);
    for (i = 0; i < GFX_WAVE_CAP + 25; i++) {
        gfx_wave_push(&wave, 1000 + (i % 20) * 50);
    }
    CHECK(wave.count == GFX_WAVE_CAP, "gfx_wave ring buffer caps at GFX_WAVE_CAP");
    gfx_clear(&g);
    gfx_wave_draw(&g, &wave, 2, 12, 124, 40, 1000, 2000, true, "u");
    CHECK(count_lit_pixels_gfx(&g) > 200, "gfx_wave_draw renders trace & min/max labels");

    /* Modal & Toast primitives */
    gfx_clear(&g);
    gfx_draw_modal(&g, "CONFIRM", "Proceed?", true);
    CHECK(count_lit_pixels_gfx(&g) > 300, "gfx_draw_modal renders dialog box");
    gfx_clear(&g);
    gfx_draw_toast(&g, "SAVED");
    CHECK(count_lit_pixels_gfx(&g) > 150, "gfx_draw_toast renders toast banner");

    /* v0.4 7x9 large numeric font, rounded pill badges, ticked progress bar, wave stats */
    gfx_clear(&g);
    gfx_draw_num_lg(&g, 2, 4, "15.4V 100%");
    CHECK(count_lit_pixels_gfx(&g) > 120, "gfx_draw_num_lg renders 7x9 hero numerals");

    gfx_clear(&g);
    gfx_draw_badge(&g, 4, 4, "GO", true);
    gfx_progress_bar_ticks(&g, 4, 18, 100, 8, 75, 4);
    gfx_draw_context_strip(&g, "ENT:SCAN", "BK:MENU");
    CHECK(count_lit_pixels_gfx(&g) > 200, "v0.4 badges, ticked bar, and context strip render");

    {
        int32_t wmin = 0, wmax = 0;
        CHECK(gfx_wave_stats(&wave, &wmin, &wmax) && wmin == 1000 && wmax == 1950,
              "gfx_wave_stats computes exact ring-buffer min/max");
    }
}

static void test_msp_protocol(void) {
    uint8_t payload[6] = { 0x10, 0x00, 0xF0, 0xFF, 0x5A, 0x00 };
    uint8_t wire[32];
    msp_parser_t parser;
    msp_frame_t frame;
    size_t n, i;
    bool got = false;
    memset(&frame, 0, sizeof(frame));

    n = msp_encode_v1(wire, sizeof(wire), '>', MSP_CMD_ATTITUDE, payload, 6U);
    CHECK(n == 12U, "MSP encode length == 12");
    CHECK(wire[0] == '$' && wire[1] == 'M' && wire[2] == '>', "MSP header bytes");

    msp_parser_init(&parser);
    for (i = 0; i < n; i++) {
        if (msp_parse_byte(&parser, wire[i], &frame)) got = true;
    }
    CHECK(got && frame.cmd == MSP_CMD_ATTITUDE && frame.size == 6U &&
          memcmp(frame.payload, payload, 6U) == 0,
          "MSP decode valid frame + payload match");

    /* Corrupt CRC */
    wire[n - 1U] ^= 0xFFU;
    got = false;
    msp_parser_init(&parser);
    for (i = 0; i < n; i++) {
        if (msp_parse_byte(&parser, wire[i], &frame)) got = true;
    }
    CHECK(!got, "MSP rejects corrupted XOR CRC");
}

static void test_crsf_protocol(void) {
    uint16_t tx_ch[16] = {
        1000, 1250, 1500, 1750, 2000, 1100, 1300, 1600,
        1900, 1500, 1000, 2000, 1500, 1500, 1200, 1800
    };
    uint16_t rx_ch[16];
    uint8_t frame[32];
    crsf_parser_t parser;
    crsf_frame_t out;
    bool got = false;
    int i;
    bool ch_ok = true;
    memset(&out, 0, sizeof(out));

    frame[0] = CRSF_SYNC_BYTE;
    frame[1] = 24U;
    frame[2] = CRSF_FRAMETYPE_RC_CHANNELS;
    crsf_pack_channels(tx_ch, &frame[3]);
    frame[25] = crsf_crc8(&frame[2], 23U);

    crsf_parser_init(&parser);
    for (i = 0; i < 26; i++) {
        if (crsf_parse_byte(&parser, frame[i], &out)) got = true;
    }
    CHECK(got && out.type == CRSF_FRAMETYPE_RC_CHANNELS && out.payload_len == 22U,
          "CRSF CRC8-DVB-S2 frame parse");

    crsf_unpack_channels(out.payload, rx_ch);
    for (i = 0; i < 16; i++) {
        int diff = (int)rx_ch[i] - (int)tx_ch[i];
        if (diff < -2 || diff > 2) ch_ok = false;
    }
    CHECK(ch_ok, "CRSF 16-channel 11-bit pack/unpack accuracy (<=2us)");

    /* Corrupt CRC */
    frame[25] ^= 0x55U;
    got = false;
    crsf_parser_init(&parser);
    for (i = 0; i < 26; i++) {
        if (crsf_parse_byte(&parser, frame[i], &out)) got = true;
    }
    CHECK(!got, "CRSF rejects corrupted CRC8");
}

static void test_lipo_math(void) {
    CHECK(lipo_detect_cells(0U) == 0U, "LiPo 0mV -> 0S");
    CHECK(lipo_detect_cells(3850U) == 1U, "LiPo 3.85V -> 1S");
    CHECK(lipo_detect_cells(7600U) == 2U, "LiPo 7.60V -> 2S");
    CHECK(lipo_detect_cells(11400U) == 3U, "LiPo 11.40V -> 3S");
    CHECK(lipo_detect_cells(15200U) == 4U, "LiPo 15.20V -> 4S");
    CHECK(lipo_detect_cells(19000U) == 5U, "LiPo 19.00V -> 5S");
    CHECK(lipo_detect_cells(25200U) == 6U, "LiPo 25.20V -> 6S");
    CHECK(lipo_cell_mv(15200U, 4U) == 3800U, "LiPo 15.20V / 4S == 3800mV/cell");
    CHECK(lipo_storage_delta_mv(3800U) == 0, "LiPo 3.80V storage delta == 0mV");
    CHECK(lipo_storage_delta_mv(4200U) == 400, "LiPo 4.20V storage delta == +400mV");
    CHECK(lipo_soc_percent(4200U) == 100 && lipo_soc_percent(3300U) == 0, "LiPo SoC bounds 0..100%");
    CHECK(strcmp(lipo_chem_label(4200U), "LiPo") == 0 &&
          strcmp(lipo_chem_label(4350U), "LiHV") == 0,
          "LiPo chemistry label distinguishes LiPo vs LiHV");
    CHECK(strcmp(lipo_storage_action(0), "STOR OK") == 0 &&
          strcmp(lipo_storage_action(200), "DISCHG") == 0 &&
          strcmp(lipo_storage_action(-200), "CHARGE") == 0,
          "LiPo storage action helper returns STOR OK / DISCHG / CHARGE");
    CHECK(strcmp(sniffer_identify_i2c(0x68), "MPU6050 IMU") == 0 &&
          strcmp(sniffer_identify_i2c(0x69), "BMI270 IMU") == 0 &&
          strcmp(sniffer_identify_i2c(0x6A), "ICM42688 IMU") == 0 &&
          strcmp(sniffer_identify_i2c(0x74), "MS5611 Baro") == 0 &&
          strcmp(sniffer_identify_i2c(0x75), "SPL06 Baro") == 0 &&
          strcmp(sniffer_identify_i2c(0x76), "BMP280 Baro") == 0 &&
          strcmp(sniffer_identify_i2c(0x77), "DPS310 Baro") == 0 &&
          strcmp(sniffer_identify_i2c(0x29), "VL53L1X ToF") == 0 &&
          strcmp(sniffer_identify_i2c(0x41), "PCA9685 PWM") == 0 &&
          strcmp(sniffer_identify_i2c(0x0D), "QMC5883L Mag") == 0 &&
          strcmp(sniffer_identify_i2c(0x1E), "HMC5883L Mag") == 0 &&
          strcmp(sniffer_identify_i2c(0x40), "INA219 Curr") == 0 &&
          strcmp(sniffer_identify_i2c(0x3C), "SSD1306 OLED") == 0,
          "I2C drone chip identification table (v0.4 expanded sensors)");
}

static void test_profiles_and_guardrails(void) {
    char fmt[32];
    const i2c_device_entry_t *dev;
    const fpv_rate_preset_t *preset;

    /* 1. Modular I2C device profiles */
    dev = i2c_profile_lookup(0x77U);
    CHECK(dev != NULL && strcmp(dev->chip, "DPS310") == 0,
          "i2c_profile_lookup resolves 0x77 -> DPS310");
    CHECK(i2c_profile_lookup(0x42U) == NULL &&
          strcmp(i2c_profile_name(0x42U), "Unknown I2C") == 0,
          "i2c_profile_lookup returns NULL & Unknown I2C for unmapped addr");
    i2c_profile_format(0x42U, fmt, sizeof(fmt));
    CHECK(strcmp(fmt, "0x42 Unknown (0x42)") == 0,
          "i2c_profile_format formats unknown address cleanly");
    CHECK(i2c_profile_count() >= 15U && i2c_profile_get(0U) != NULL &&
          i2c_profile_lookup_by_chip("ICM42688") != NULL &&
          i2c_profile_lookup_by_chip("VL53L1X") != NULL &&
          i2c_profile_lookup_by_chip("PCA9685") != NULL,
          "i2c_profile_count (>=15) & lookup_by_chip resolve v0.4 sensors");

    /* 2. Modular MSP/CRSF protocol defs & rate presets */
    {
        uint16_t msp_att = MSP_CMD_ATTITUDE;
        uint16_t msp2_bind = MSP2_BETAFLIGHT_BIND;
        uint8_t crsf_ls = CRSF_FRAMETYPE_LINK_STATS;
        uint8_t crsf_rc = CRSF_FRAMETYPE_RC_CHANNELS;
        CHECK(msp_att == 108U && msp2_bind == 0x3000U &&
              crsf_ls == 0x14U && crsf_rc == 0x16U,
              "msp_crsf_defs constants match MSP v1/v2 & CRSF specs");
    }
    CHECK(strcmp(vtx_band_label(5U), "R") == 0 &&
          strcmp(vtx_power_label(2U), "100mW") == 0 &&
          vtx_band_freq_mhz(5U, 1U) == 5658U,
          "VTX band/power/frequency helpers (R1 5658MHz 100mW)");
    CHECK(strcmp(msp_cmd_name(MSP_CMD_VTX_CONFIG), "VTX_CONFIG") == 0 &&
          strcmp(crsf_frametype_name(CRSF_FRAMETYPE_LINK_STATS), "LINK_STATS") == 0 &&
          crsf_rf_mode_hz(3U) == 250U,
          "MSP/CRSF name & RF rate lookup helpers");
    preset = fpv_rate_preset_get(1U);
    CHECK(fpv_rate_preset_count() >= 4U && preset != NULL &&
          strcmp(preset->name, "Freestyle") == 0 &&
          fpv_rate_preset_find("Race") != NULL &&
          fpv_rate_preset_find("LongRange") != NULL,
          "FPV rate/PID presets table & lookup populated");
    CHECK(crsf_grade_link(100U, -55, 9, true) == LINK_GRADE_EXCELLENT &&
          crsf_grade_link(62U, -98, -4, true) == LINK_GRADE_WEAK &&
          crsf_grade_link(0U, -120, -10, false) == LINK_GRADE_LOST &&
          crsf_link_margin_db(-58, 250U) == 50,
          "CRSF link grading & RF sensitivity margin math");
    CHECK(strcmp(fpv_health_verdict(100U, false), "GO") == 0 &&
          strcmp(fpv_health_verdict(75U, false), "CAUTION") == 0 &&
          strcmp(fpv_health_verdict(90U, true), "FAULT") == 0,
          "FPV health verdict grades GO / CAUTION / FAULT");

    /* 3. Hardened PWM/ESC pulse clamping & disarm guardrails */
    CHECK(app_pwm_clamp_us(500) == PWM_MIN_US &&
          app_pwm_clamp_us(900) == 900U &&
          app_pwm_clamp_us(1500) == 1500U &&
          app_pwm_clamp_us(2100) == 2100U &&
          app_pwm_clamp_us(2600) == PWM_MAX_US,
          "PWM strict pulse clamp enforces 900..2100us bounds");

    mock_drone_init();
    app_pwm_init();
    app_pwm_enter();
    app_pwm_set_target_us(2500);
    CHECK(app_pwm_get_us() == PWM_MAX_US && !app_pwm_is_armed() && !mock_drone_get_pwm_enabled(),
          "PWM target clamps to 2100us and stays disabled while disarmed");
    app_pwm_set_target_us(400);
    CHECK(app_pwm_get_us() == PWM_MIN_US && !mock_drone_get_pwm_enabled(),
          "PWM target clamps to 900us and stays disabled while disarmed");
    app_pwm_disarm();
    CHECK(!app_pwm_is_armed() && app_pwm_get_us() == PWM_SAFE_US && !mock_drone_get_pwm_enabled(),
          "app_pwm_disarm forces SAFE/DISARMED 1000us output off");
}

static void test_ui_navigation(void) {
    mock_drone_init();
    os_init();

    /* 0. Boot splash & self-test + BACK skip */
    step_frames(18, 50); /* 900ms into boot splash: all 4 self-test items revealed */
    CHECK(os_is_booting() && count_lit_pixels() > 200, "Boot splash + self-test renders");
    save_snapshot("00_boot_splash");
    press_btn(HAL_BTN_BACK); /* Skip splash immediately */
    CHECK(!os_is_booting() && os_get_active_app() == APP_ID_MENU, "BACK skips boot splash to Main Menu");
    save_snapshot("01_main_menu");

    /* 0b. Enter Field Triage (Index 0): PASS, LOW-CELL, SHORT, and NO-RX states */
    press_btn(HAL_BTN_ENTER);
    step_frames(10, 40);
    {
        const triage_report_t *rep = app_triage_get_report();
        CHECK(os_get_active_app() == APP_ID_TRIAGE, "Navigated to Field Triage app");
        CHECK(rep->bat_status == TRIAGE_PASS && rep->crs_status == TRIAGE_PASS &&
              rep->msp_status == TRIAGE_PASS && rep->bus_status == TRIAGE_PASS &&
              rep->overall == TRIAGE_PASS && rep->health_score == 100U &&
              strcmp(rep->verdict, "GO") == 0,
              "Field Triage PASS state (100% GO across BAT/CRS/MSP/BUS)");
        save_snapshot("01b_app_triage_pass");

        /* Low-cell state: 4S @ 3.40V/cell (13600mV) */
        mock_drone_set_vbat_mv(13600U);
        step_frames(3, 40);
        CHECK(rep->bat_status == TRIAGE_FAIL && strcmp(rep->bat_label, "LOW") == 0 &&
              rep->overall == TRIAGE_FAIL && strcmp(rep->verdict, "FAULT") == 0 &&
              strcmp(rep->root_cause, "LOW CELL") == 0 && rep->health_score == 65U,
              "Field Triage LOW-CELL fault + #1 root cause & score (65% FAULT)");
        save_snapshot("01c_app_triage_low");

        /* Continuity short state */
        mock_drone_set_short(true);
        step_frames(3, 40);
        CHECK(rep->bat_status == TRIAGE_FAIL && rep->bat_short &&
              rep->bus_status == TRIAGE_FAIL && strcmp(rep->bat_label, "SHORT") == 0 &&
              strcmp(rep->root_cause, "SHORT DETECTED") == 0 && rep->health_score <= 15U,
              "Field Triage SHORT-CIRCUIT fault caps score <=15% + #1 root cause");
        save_snapshot("01d_app_triage_short");

        /* No-RX state */
        mock_drone_set_short(false);
        mock_drone_set_vbat_mv(15400U);
        mock_drone_set_crsf_enabled(false);
        press_btn(HAL_BTN_ENTER); /* Rescan clears old CRSF frames */
        step_frames(4, 40);
        CHECK(rep->bat_status == TRIAGE_PASS && rep->crs_status == TRIAGE_FAIL &&
              strcmp(rep->crs_label, "NO-RX") == 0 &&
              strcmp(rep->root_cause, "RX NO LINK") == 0,
              "Field Triage NO-RX fault + #1 root cause");
        save_snapshot("01e_app_triage_norx");

        /* Detail view toggle */
        press_btn(HAL_BTN_DOWN);
        save_snapshot("01f_app_triage_detail");
        press_btn(HAL_BTN_UP);

        mock_drone_set_crsf_enabled(true);
        step_frames(4, 40);
    }
    press_btn(HAL_BTN_BACK);

    /* 1. Enter MSP App (Index 1): 2D Horizon + PID + Rate Presets + Save Modal */
    press_btn(HAL_BTN_DOWN);
    press_btn(HAL_BTN_ENTER);
    step_frames(12, 25);
    CHECK(os_get_active_app() == APP_ID_MSP, "Navigated to MSP app");
    save_snapshot("02_app_msp_horizon");
    press_btn(HAL_BTN_DOWN); /* PID view */
    save_snapshot("03_app_msp_pid");
    {
        uint8_t pid_after[9];
        CHECK(app_msp_apply_preset(2U), "MSP applies Race rate/PID preset");
        app_msp_get_pid(pid_after);
        CHECK(pid_after[0] == 50U && pid_after[1] == 75U && pid_after[2] == 34U,
              "MSP Race preset updates Roll PID to 50/75/34");
    }
    press_btn(HAL_BTN_UP);   /* Back to Attitude */
    press_btn(HAL_BTN_UP);   /* Wrap to Save view */
    press_btn(HAL_BTN_ENTER); /* Open EEPROM Save modal */
    CHECK(ui_modal_is_open(), "MSP EEPROM Save opens modal dialog");
    press_btn(HAL_BTN_DOWN); /* Toggle [NO] -> [YES] */
    save_snapshot("03b_msp_save_modal");
    press_btn(HAL_BTN_ENTER); /* Confirm save */
    step_frames(4, 20);
    CHECK(!ui_modal_is_open() && mock_drone_get_eeprom_writes() == 1U,
          "MSP Save modal confirmation writes EEPROM");
    press_btn(HAL_BTN_BACK);

    /* 2. Enter CRSF App: Dual-Stick + CH1-8 + Link Stats */
    press_btn(HAL_BTN_DOWN);
    press_btn(HAL_BTN_ENTER);
    step_frames(10, 25);
    CHECK(os_get_active_app() == APP_ID_CRSF, "Navigated to CRSF app");
    save_snapshot("04_app_crsf_sticks");
    press_btn(HAL_BTN_DOWN); /* CH1-8 */
    save_snapshot("04b_app_crsf_ch");
    press_btn(HAL_BTN_DOWN); /* CH9-16 */
    press_btn(HAL_BTN_DOWN); /* Link Stats */
    save_snapshot("05_app_crsf_stats");
    press_btn(HAL_BTN_BACK);

    /* 3. Enter PWM App + 1.5s hold-ENTER arming gate + scrolling waveform */
    press_btn(HAL_BTN_DOWN);
    press_btn(HAL_BTN_ENTER);
    CHECK(os_get_active_app() == APP_ID_PWM && !app_pwm_is_armed(), "PWM starts disarmed (safe)");
    save_snapshot("06_app_pwm_safe");
    hold_btn(HAL_BTN_ENTER, 1600U);
    CHECK(app_pwm_is_armed() && mock_drone_get_pwm_enabled(), "PWM arms after 1.5s hold-ENTER");
    press_btn(HAL_BTN_UP);
    press_btn(HAL_BTN_UP);
    step_frames(8, 35);
    CHECK(app_pwm_get_us() == 1050U, "PWM steps +25us per UP press");
    save_snapshot("07_app_pwm_wave");
    /* Verify hold-ENTER toggles back to SAFE/DISARMED */
    hold_btn(HAL_BTN_ENTER, 700U);
    CHECK(!app_pwm_is_armed() && !mock_drone_get_pwm_enabled() && app_pwm_get_us() == PWM_SAFE_US,
          "PWM hold-ENTER toggles back to SAFE/DISARMED");
    /* Re-arm and verify BACK auto-disarms on app exit */
    hold_btn(HAL_BTN_ENTER, 1600U);
    CHECK(app_pwm_is_armed() && mock_drone_get_pwm_enabled(), "PWM re-arms after 1.5s hold-ENTER");
    press_btn(HAL_BTN_BACK);
    CHECK(!app_pwm_is_armed() && !mock_drone_get_pwm_enabled(), "PWM auto-disarms on BACK exit");

    /* 4. Enter LiPo App: Monitor + Voltage Waveform + Sag Delta + Continuity Short */
    press_btn(HAL_BTN_DOWN);
    press_btn(HAL_BTN_ENTER);
    step_frames(15, 40);
    CHECK(os_get_active_app() == APP_ID_LIPO, "Navigated to LiPo app");
    save_snapshot("08_app_lipo");
    press_btn(HAL_BTN_ENTER); /* Waveform scope mode */
    mock_drone_set_sag_mode(true);
    step_frames(20, 40);
    CHECK(app_lipo_get_sag_mv() > 100U, "LiPo scope measures live voltage sag/ripple delta");
    save_snapshot("08b_app_lipo_wave");
    mock_drone_set_sag_mode(false);
    press_btn(HAL_BTN_ENTER); /* Continuity mode */
    mock_drone_set_short(true);
    step_frames(3, 20);
    save_snapshot("09_app_lipo_short");
    mock_drone_set_short(false);
    press_btn(HAL_BTN_BACK);

    /* 5. Enter Sniffer App */
    press_btn(HAL_BTN_DOWN);
    press_btn(HAL_BTN_ENTER);
    step_frames(3, 20);
    CHECK(os_get_active_app() == APP_ID_SNIFFER, "Navigated to Sniffer app");
    save_snapshot("10_app_sniffer_i2c");
    press_btn(HAL_BTN_DOWN);
    press_btn(HAL_BTN_DOWN);
    press_btn(HAL_BTN_DOWN);
    save_snapshot("11_app_sniffer_uart");
    press_btn(HAL_BTN_BACK);

    /* 6. Enter Settings App: Contrast, Flip 180, Buzzer Mute, Auto-Dim, Reset Defaults */
    press_btn(HAL_BTN_DOWN);
    press_btn(HAL_BTN_ENTER);
    CHECK(os_get_active_app() == APP_ID_SETTINGS, "Navigated to Settings app");

    /* Adjust contrast down by 30 (200 -> 170) */
    press_btn(HAL_BTN_ENTER);
    press_btn(HAL_BTN_DOWN);
    press_btn(HAL_BTN_DOWN);
    press_btn(HAL_BTN_ENTER);
    CHECK(app_settings_get_contrast() == 170U && s_hal_contrast == 170U,
          "Settings contrast updates HAL (0x81) to 170");

    /* Toggle Flip 180 ON */
    press_btn(HAL_BTN_DOWN);
    press_btn(HAL_BTN_ENTER);
    CHECK(app_settings_is_flipped() && s_hal_flipped, "Settings Flip 180 toggles ON in HAL");

    /* Toggle Buzzer Mute ON */
    press_btn(HAL_BTN_DOWN);
    press_btn(HAL_BTN_ENTER);
    {
        uint32_t tones_before = s_buzzer_tones;
        hal_buzzer_tone(2000, 50);
        CHECK(app_settings_is_muted() && s_hal_muted && s_buzzer_tones == tones_before,
              "Settings Buzzer Mute silences HAL buzzer");
    }

    /* Cycle Auto-Dim (default 60s -> 120s -> OFF -> 30s) */
    press_btn(HAL_BTN_DOWN);
    press_btn(HAL_BTN_ENTER); /* 120s */
    press_btn(HAL_BTN_ENTER); /* OFF */
    press_btn(HAL_BTN_ENTER); /* 30s */
    CHECK(app_settings_get_dim_ms() == 30000U, "Settings Auto-Dim cycles to 30s");
    save_snapshot("12_app_settings");

    /* Verify NVS/Preferences persistence across app_settings_init() reload */
    app_settings_init();
    CHECK(app_settings_get_contrast() == 170U &&
          app_settings_is_flipped() &&
          app_settings_is_muted() &&
          app_settings_get_dim_ms() == 30000U,
          "Settings persist via hal_prefs_load_u32/save_u32 across reload");

    /* Restore cursor back to Auto-Dim row (index 3) after init reset */
    press_btn(HAL_BTN_DOWN);
    press_btn(HAL_BTN_DOWN);
    press_btn(HAL_BTN_DOWN);

    /* Test idle auto-dim trigger after 30s + wake on input */
    step_frames(1, 31000U);
    CHECK(os_is_dimmed() && s_hal_contrast < 170U, "Auto-Dim lowers OLED contrast after 30s idle");

    /* Move to Reset Defaults (also wakes display) */
    press_btn(HAL_BTN_DOWN);
    CHECK(!os_is_dimmed() && s_hal_contrast == 170U, "Button input wakes OLED from Auto-Dim");
    press_btn(HAL_BTN_ENTER); /* Open Reset Defaults modal */
    CHECK(ui_modal_is_open(), "Reset Defaults opens modal confirmation");
    press_btn(HAL_BTN_DOWN);  /* Select YES */
    press_btn(HAL_BTN_ENTER); /* Confirm reset */
    CHECK(app_settings_get_contrast() == SETTINGS_DEFAULT_CONTRAST &&
          !app_settings_is_flipped() &&
          !app_settings_is_muted() &&
          app_settings_get_dim_ms() == 60000U,
          "Reset Defaults restores all settings & HAL state");

    press_btn(HAL_BTN_BACK);
    CHECK(os_get_active_app() == APP_ID_MENU, "Returned cleanly to Main Menu");
}

int main(void) {
    printf("=== duke-fpv-tool Headless Verification Suite v0.4 ===\n");
    test_gfx_primitives();
    test_msp_protocol();
    test_crsf_protocol();
    test_lipo_math();
    test_profiles_and_guardrails();
    test_ui_navigation();
    printf("=== SUMMARY: %d passed, %d failed (total %d) ===\n",
           s_tests_run - s_tests_failed, s_tests_failed, s_tests_run);
    return (s_tests_failed == 0) ? 0 : 1;
}
