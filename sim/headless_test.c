#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

#include "../firmware/src/hal/hal.h"
#include "../firmware/src/ui/gfx.h"
#include "../firmware/src/ui/menu.h"
#include "../firmware/src/apps/app_msp.h"
#include "../firmware/src/apps/app_crsf.h"
#include "../firmware/src/apps/app_pwm.h"
#include "../firmware/src/apps/app_lipo.h"
#include "../firmware/src/apps/app_sniffer.h"
#include "mock_drone.h"

/* ==================== Headless Test HAL ==================== */
static uint32_t s_now_ms = 0;
static bool s_btn_down[HAL_BTN_COUNT];
static uint32_t s_btn_start[HAL_BTN_COUNT];
static hal_btn_event_t s_btn_evt[HAL_BTN_COUNT];
static uint8_t s_last_fb[HAL_FB_SIZE];
static int s_tests_run = 0;
static int s_tests_failed = 0;

uint32_t hal_millis(void) { return s_now_ms; }
void hal_display_flush(const uint8_t *fb) { memcpy(s_last_fb, fb, HAL_FB_SIZE); }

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
    (void)freq_hz; (void)duration_ms;
}
void hal_buzzer_stop(void) {}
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

static int count_lit_pixels(void) {
    const gfx_t *g = os_get_gfx();
    int x, y, lit = 0;
    for (y = 0; y < HAL_DISPLAY_H; y++) {
        for (x = 0; x < HAL_DISPLAY_W; x++) {
            if (gfx_get_pixel(g, x, y)) lit++;
        }
    }
    return lit;
}

/* ==================== Unit Tests ==================== */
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
    CHECK(strcmp(sniffer_identify_i2c(0x68), "MPU6050 IMU") == 0 &&
          strcmp(sniffer_identify_i2c(0x69), "BMI270 IMU") == 0 &&
          strcmp(sniffer_identify_i2c(0x76), "BMP280 Baro") == 0 &&
          strcmp(sniffer_identify_i2c(0x0D), "QMC5883L Mag") == 0 &&
          strcmp(sniffer_identify_i2c(0x3C), "SSD1306 OLED") == 0,
          "I2C drone chip identification table");
}

static void test_ui_navigation(void) {
    mock_drone_init();
    os_init();
    step_frames(5, 20);

    CHECK(os_get_active_app() == APP_ID_MENU && count_lit_pixels() > 100, "Main Menu renders");
    save_snapshot("01_main_menu");

    /* 1. Enter MSP App */
    press_btn(HAL_BTN_ENTER);
    step_frames(10, 20);
    CHECK(os_get_active_app() == APP_ID_MSP, "Navigated to MSP app");
    save_snapshot("02_app_msp_att");
    press_btn(HAL_BTN_DOWN); /* PID view */
    save_snapshot("03_app_msp_pid");
    press_btn(HAL_BTN_BACK);

    /* 2. Enter CRSF App */
    press_btn(HAL_BTN_DOWN);
    press_btn(HAL_BTN_ENTER);
    step_frames(10, 25);
    CHECK(os_get_active_app() == APP_ID_CRSF, "Navigated to CRSF app");
    save_snapshot("04_app_crsf_ch");
    press_btn(HAL_BTN_DOWN); /* CH9-16 */
    press_btn(HAL_BTN_DOWN); /* Link Stats */
    save_snapshot("05_app_crsf_stats");
    press_btn(HAL_BTN_BACK);

    /* 3. Enter PWM App + test 1.5s hold-ENTER arming safety gate */
    press_btn(HAL_BTN_DOWN);
    press_btn(HAL_BTN_ENTER);
    CHECK(os_get_active_app() == APP_ID_PWM && !app_pwm_is_armed(), "PWM starts disarmed (safe)");
    save_snapshot("06_app_pwm_safe");
    hold_btn(HAL_BTN_ENTER, 1600U);
    CHECK(app_pwm_is_armed() && mock_drone_get_pwm_enabled(), "PWM arms after 1.5s hold-ENTER");
    press_btn(HAL_BTN_UP);
    press_btn(HAL_BTN_UP);
    CHECK(app_pwm_get_us() == 1050U, "PWM steps +25us per UP press");
    save_snapshot("07_app_pwm_armed");
    press_btn(HAL_BTN_BACK);
    CHECK(!app_pwm_is_armed() && !mock_drone_get_pwm_enabled(), "PWM disarms on BACK");

    /* 4. Enter LiPo App */
    press_btn(HAL_BTN_DOWN);
    press_btn(HAL_BTN_ENTER);
    step_frames(3, 20);
    CHECK(os_get_active_app() == APP_ID_LIPO, "Navigated to LiPo app");
    save_snapshot("08_app_lipo");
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
    press_btn(HAL_BTN_DOWN); /* scroll / UART view */
    press_btn(HAL_BTN_DOWN);
    press_btn(HAL_BTN_DOWN);
    save_snapshot("11_app_sniffer_uart");
    press_btn(HAL_BTN_BACK);
    CHECK(os_get_active_app() == APP_ID_MENU, "Returned cleanly to Main Menu");
}

int main(void) {
    printf("=== duke-fpv-tool Headless Verification Suite ===\n");
    test_msp_protocol();
    test_crsf_protocol();
    test_lipo_math();
    test_ui_navigation();
    printf("=== SUMMARY: %d passed, %d failed (total %d) ===\n",
           s_tests_run - s_tests_failed, s_tests_failed, s_tests_run);
    return (s_tests_failed == 0) ? 0 : 1;
}
