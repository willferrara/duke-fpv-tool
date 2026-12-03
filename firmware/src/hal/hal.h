#ifndef DUKE_FPV_HAL_H
#define DUKE_FPV_HAL_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define HAL_DISPLAY_W   128
#define HAL_DISPLAY_H   64
#define HAL_FB_SIZE     ((HAL_DISPLAY_W * HAL_DISPLAY_H) / 8)

typedef enum {
    HAL_BTN_UP = 0,
    HAL_BTN_DOWN = 1,
    HAL_BTN_ENTER = 2,
    HAL_BTN_BACK = 3,
    HAL_BTN_COUNT = 4
} hal_btn_id_t;

typedef enum {
    HAL_EVT_NONE = 0,
    HAL_EVT_PRESS = 1,
    HAL_EVT_HOLD = 2
} hal_btn_event_t;

typedef struct {
    uint32_t baud;
    char proto[16];
    uint32_t bytes_seen;
    bool detected;
} hal_uart_sniff_t;

/* Timing */
uint32_t hal_millis(void);

/* 128x64 1-bit page-major framebuffer flush (SSD1306 layout) */
void hal_display_flush(const uint8_t *fb);

/* Display hardware controls (SSD1306 0x81 contrast & 180-deg flip) */
void hal_display_set_contrast(uint8_t contrast);
void hal_display_set_flip(bool flipped);

/* 4-button debounced input */
hal_btn_event_t hal_btn_poll(hal_btn_id_t btn);
bool hal_btn_is_down(hal_btn_id_t btn);
uint32_t hal_btn_held_ms(hal_btn_id_t btn);

/* Piezo buzzer */
void hal_buzzer_tone(uint16_t freq_hz, uint16_t duration_ms);
void hal_buzzer_stop(void);
void hal_buzzer_set_muted(bool muted);
bool hal_buzzer_is_muted(void);

/* MSP UART TX/RX */
size_t hal_msp_write(const uint8_t *buf, size_t len);
size_t hal_msp_read(uint8_t *buf, size_t max_len);

/* ExpressLRS CRSF UART RX */
size_t hal_crsf_read(uint8_t *buf, size_t max_len);

/* Motor / ESC / Servo PWM output */
void hal_pwm_set_us(uint16_t us, uint16_t freq_hz, bool enabled);

/* 1S-6S LiPo ADC pack voltage (scaled mV) & continuity sense (Ohms) */
uint32_t hal_adc_read_mv(void);
uint16_t hal_continuity_read_ohm(void);

/* I2C bus probe (0x08..0x77) */
bool hal_i2c_probe(uint8_t addr);

/* UART baud / protocol sniffer */
void hal_uart_sniff_poll(hal_uart_sniff_t *out);

/* Persistent pack cycle counter */
uint32_t hal_nv_get_cycles(void);
void hal_nv_set_cycles(uint32_t cycles);

/* Hardware self-test bitmask */
#define HAL_SELFTEST_OLED   (1U << 0)
#define HAL_SELFTEST_ADC    (1U << 1)
#define HAL_SELFTEST_UART   (1U << 2)
#define HAL_SELFTEST_PWM    (1U << 3)
uint8_t hal_self_test(void);

/* Persistent OS settings */
typedef struct {
    uint8_t contrast;     /* 0..255 */
    uint8_t flip_180;     /* 0=OFF, 1=ON */
    uint8_t buzzer_mute;  /* 0=OFF, 1=ON */
    uint8_t auto_dim_idx; /* 0=OFF, 1=30s, 2=60s, 3=120s */
} hal_settings_t;

bool hal_nv_load_settings(hal_settings_t *out);
void hal_nv_save_settings(const hal_settings_t *in);

/* Generic key-value persistence (ESP32 NVS Preferences on hardware, mock on sim) */
bool hal_prefs_load_u32(const char *key, uint32_t *out_val);
bool hal_prefs_save_u32(const char *key, uint32_t val);

#ifdef __cplusplus
}
#endif

#endif /* DUKE_FPV_HAL_H */
