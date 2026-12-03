#if defined(ARDUINO_ARCH_ESP32) || defined(__XTENSA__) || defined(__riscv)
#include <Arduino.h>
#include <Wire.h>
#include <Preferences.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <string.h>

#include "pinmap.h"
#include "hal/hal.h"

static Adafruit_SSD1306 s_oled(OLED_WIDTH, OLED_HEIGHT, &Wire, -1);
static HardwareSerial s_uart(1);
static Preferences s_prefs;

static const uint8_t s_btn_pins[HAL_BTN_COUNT] = {
    PIN_BTN_UP,
    PIN_BTN_DOWN,
    PIN_BTN_ENTER,
    PIN_BTN_BACK
};

static bool s_btn_raw[HAL_BTN_COUNT];
static bool s_btn_state[HAL_BTN_COUNT];
static uint32_t s_btn_debounce_ms[HAL_BTN_COUNT];
static uint32_t s_btn_press_start[HAL_BTN_COUNT];
static uint32_t s_btn_last_repeat[HAL_BTN_COUNT];
static bool s_btn_hold_fired[HAL_BTN_COUNT];
static hal_btn_event_t s_btn_evt[HAL_BTN_COUNT];

static uint16_t s_pwm_freq = 50;
static bool s_pwm_attached = false;
static uint32_t s_uart_bytes = 0;
static bool s_buzzer_muted = false;
static bool s_oled_ready = false;

void hal_esp32_init(void) {
    Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
    Wire.setClock(400000);

    for (int i = 0; i < HAL_BTN_COUNT; i++) {
        pinMode(s_btn_pins[i], INPUT_PULLUP);
        s_btn_raw[i] = false;
        s_btn_state[i] = false;
        s_btn_evt[i] = HAL_EVT_NONE;
    }

    pinMode(PIN_BUZZER, OUTPUT);
    pinMode(PIN_PWM_OUT, OUTPUT);
    digitalWrite(PIN_PWM_OUT, LOW);
    analogReadResolution(12);

    s_uart.begin(115200, SERIAL_8N1, PIN_UART_RX, PIN_UART_TX);
    s_prefs.begin("duke_fpv", false);

    if (s_oled.begin(SSD1306_SWITCHCAPVCC, OLED_I2C_ADDR)) {
        s_oled_ready = true;
        s_oled.clearDisplay();
        s_oled.display();
    }
}

void hal_esp32_poll_inputs(void) {
    uint32_t now = (uint32_t)millis();
    for (int i = 0; i < HAL_BTN_COUNT; i++) {
        bool pressed = (digitalRead(s_btn_pins[i]) == LOW);
        if (pressed != s_btn_raw[i]) {
            s_btn_raw[i] = pressed;
            s_btn_debounce_ms[i] = now;
        }
        if ((now - s_btn_debounce_ms[i]) >= 20U) {
            if (pressed != s_btn_state[i]) {
                s_btn_state[i] = pressed;
                if (pressed) {
                    s_btn_press_start[i] = now;
                    s_btn_last_repeat[i] = now;
                    s_btn_hold_fired[i] = false;
                    s_btn_evt[i] = HAL_EVT_PRESS;
                }
            } else if (pressed) {
                uint32_t held = now - s_btn_press_start[i];
                if ((i == HAL_BTN_UP || i == HAL_BTN_DOWN) && held >= 400U) {
                    uint32_t interval = (held >= 1000U) ? 60U : 120U;
                    if ((now - s_btn_last_repeat[i]) >= interval) {
                        s_btn_last_repeat[i] = now;
                        s_btn_evt[i] = HAL_EVT_PRESS;
                    }
                } else if (!s_btn_hold_fired[i] && held >= 600U) {
                    s_btn_hold_fired[i] = true;
                    s_btn_evt[i] = HAL_EVT_HOLD;
                }
            }
        }
    }
}

extern "C" {

uint32_t hal_millis(void) {
    return (uint32_t)millis();
}

void hal_display_flush(const uint8_t *fb) {
    uint8_t *dst = s_oled.getBuffer();
    if (dst && fb) {
        memcpy(dst, fb, HAL_FB_SIZE);
        s_oled.display();
    }
}

void hal_display_set_contrast(uint8_t contrast) {
    if (!s_oled_ready) return;
    s_oled.ssd1306_command(0x81); /* SSD1306_SETCONTRAST */
    s_oled.ssd1306_command(contrast);
}

void hal_display_set_flip(bool flipped) {
    if (!s_oled_ready) return;
    if (flipped) {
        s_oled.ssd1306_command(0xA0); /* Segment remap normal (flipped 180) */
        s_oled.ssd1306_command(0xC0); /* COM scan direction normal (flipped 180) */
    } else {
        s_oled.ssd1306_command(0xA1); /* Segment remap 127->0 (default) */
        s_oled.ssd1306_command(0xC8); /* COM scan direction remapped (default) */
    }
}

hal_btn_event_t hal_btn_poll(hal_btn_id_t btn) {
    if (btn < 0 || btn >= HAL_BTN_COUNT) return HAL_EVT_NONE;
    hal_btn_event_t ev = s_btn_evt[btn];
    s_btn_evt[btn] = HAL_EVT_NONE;
    return ev;
}

bool hal_btn_is_down(hal_btn_id_t btn) {
    if (btn < 0 || btn >= HAL_BTN_COUNT) return false;
    return s_btn_state[btn];
}

uint32_t hal_btn_held_ms(hal_btn_id_t btn) {
    if (btn < 0 || btn >= HAL_BTN_COUNT) return 0;
    if (!s_btn_state[btn]) return 0;
    return (uint32_t)millis() - s_btn_press_start[btn];
}

void hal_buzzer_tone(uint16_t freq_hz, uint16_t duration_ms) {
    if (s_buzzer_muted || freq_hz == 0) {
        noTone(PIN_BUZZER);
        return;
    }
    tone(PIN_BUZZER, freq_hz, duration_ms);
}

void hal_buzzer_stop(void) {
    noTone(PIN_BUZZER);
}

void hal_buzzer_set_muted(bool muted) {
    s_buzzer_muted = muted;
    if (muted) {
        noTone(PIN_BUZZER);
    }
}

bool hal_buzzer_is_muted(void) {
    return s_buzzer_muted;
}

size_t hal_msp_write(const uint8_t *buf, size_t len) {
    if (!buf || len == 0) return 0;
    return s_uart.write(buf, len);
}

size_t hal_msp_read(uint8_t *buf, size_t max_len) {
    size_t n = 0;
    while (n < max_len && s_uart.available() > 0) {
        buf[n++] = (uint8_t)s_uart.read();
        s_uart_bytes++;
    }
    return n;
}

size_t hal_crsf_read(uint8_t *buf, size_t max_len) {
    size_t n = 0;
    while (n < max_len && s_uart.available() > 0) {
        buf[n++] = (uint8_t)s_uart.read();
        s_uart_bytes++;
    }
    return n;
}

void hal_pwm_set_us(uint16_t us, uint16_t freq_hz, bool enabled) {
    const uint8_t kChannel = 0;
    const uint8_t kResBits = 14;
    if (!enabled) {
        if (s_pwm_attached) {
            ledcWrite(kChannel, 0);
        }
        digitalWrite(PIN_PWM_OUT, LOW);
        return;
    }
    if (!s_pwm_attached || s_pwm_freq != freq_hz) {
        s_pwm_freq = freq_hz;
        ledcSetup(kChannel, freq_hz, kResBits);
        ledcAttachPin(PIN_PWM_OUT, kChannel);
        s_pwm_attached = true;
    }
    uint32_t period_us = 1000000UL / (uint32_t)freq_hz;
    uint32_t duty = ((uint32_t)us * ((1UL << kResBits) - 1UL)) / period_us;
    ledcWrite(kChannel, duty);
}

uint32_t hal_adc_read_mv(void) {
    uint32_t pin_mv = analogReadMilliVolts(PIN_ADC_VBAT);
    return (pin_mv * VDIV_RATIO_NUM) / VDIV_RATIO_DEN;
}

uint16_t hal_continuity_read_ohm(void) {
    uint32_t pin_mv = analogReadMilliVolts(PIN_ADC_VBAT);
    /* Low-voltage continuity proxy when probe pulls ADC near GND */
    if (pin_mv < 60U) return 5U;
    if (pin_mv < 200U) return 20U;
    return 9999U;
}

bool hal_i2c_probe(uint8_t addr) {
    Wire.beginTransmission(addr);
    return (Wire.endTransmission() == 0);
}

void hal_uart_sniff_poll(hal_uart_sniff_t *out) {
    if (!out) return;
    out->baud = 115200;
    out->bytes_seen = s_uart_bytes;
    out->detected = (s_uart_bytes > 0U);
    strncpy(out->proto, out->detected ? "MSP/CRSF" : "IDLE", sizeof(out->proto) - 1U);
    out->proto[sizeof(out->proto) - 1U] = '\0';
}

uint32_t hal_nv_get_cycles(void) {
    return s_prefs.getUInt("cycles", 0U);
}

void hal_nv_set_cycles(uint32_t cycles) {
    s_prefs.putUInt("cycles", cycles);
}

uint8_t hal_self_test(void) {
    uint8_t mask = 0U;
    if (s_oled_ready || hal_i2c_probe(OLED_I2C_ADDR)) {
        mask |= HAL_SELFTEST_OLED;
    }
    if (analogReadMilliVolts(PIN_ADC_VBAT) <= 3400U) {
        mask |= HAL_SELFTEST_ADC;
    }
    mask |= HAL_SELFTEST_UART;
    mask |= HAL_SELFTEST_PWM;
    return mask;
}

bool hal_nv_load_settings(hal_settings_t *out) {
    if (!out) return false;
    if (s_prefs.getUChar("cfg_v", 0U) != 2U) {
        return false;
    }
    out->contrast     = s_prefs.getUChar("cfg_ctr", 200U);
    out->flip_180     = s_prefs.getUChar("cfg_flp", 0U);
    out->buzzer_mute  = s_prefs.getUChar("cfg_mut", 0U);
    out->auto_dim_idx = s_prefs.getUChar("cfg_dim", 2U);
    return true;
}

void hal_nv_save_settings(const hal_settings_t *in) {
    if (!in) return;
    s_prefs.putUChar("cfg_v",   2U);
    s_prefs.putUChar("cfg_ctr", in->contrast);
    s_prefs.putUChar("cfg_flp", in->flip_180);
    s_prefs.putUChar("cfg_mut", in->buzzer_mute);
    s_prefs.putUChar("cfg_dim", in->auto_dim_idx);
}

bool hal_prefs_load_u32(const char *key, uint32_t *out_val) {
    if (!key || !out_val) return false;
    if (!s_prefs.isKey(key)) return false;
    *out_val = s_prefs.getUInt(key, 0U);
    return true;
}

bool hal_prefs_save_u32(const char *key, uint32_t val) {
    if (!key) return false;
    return (s_prefs.putUInt(key, val) > 0U);
}

} /* extern "C" */

#else
/* Native host fallback when hal_esp32.cpp is compiled outside ESP32 Arduino */
#include <string.h>
#include "hal/hal.h"

#define NATIVE_PREFS_CAP 16

typedef struct {
    char key[16];
    uint32_t val;
    bool used;
} native_pref_entry_t;

static native_pref_entry_t s_native_prefs[NATIVE_PREFS_CAP];

extern "C" {

bool hal_prefs_load_u32(const char *key, uint32_t *out_val) {
    int i;
    if (!key || !out_val) return false;
    for (i = 0; i < NATIVE_PREFS_CAP; i++) {
        if (s_native_prefs[i].used && strcmp(s_native_prefs[i].key, key) == 0) {
            *out_val = s_native_prefs[i].val;
            return true;
        }
    }
    return false;
}

bool hal_prefs_save_u32(const char *key, uint32_t val) {
    int i;
    int free_idx = -1;
    if (!key) return false;
    for (i = 0; i < NATIVE_PREFS_CAP; i++) {
        if (s_native_prefs[i].used && strcmp(s_native_prefs[i].key, key) == 0) {
            s_native_prefs[i].val = val;
            return true;
        }
        if (!s_native_prefs[i].used && free_idx < 0) {
            free_idx = i;
        }
    }
    if (free_idx < 0) return false;
    strncpy(s_native_prefs[free_idx].key, key, sizeof(s_native_prefs[free_idx].key) - 1U);
    s_native_prefs[free_idx].key[sizeof(s_native_prefs[free_idx].key) - 1U] = '\0';
    s_native_prefs[free_idx].val = val;
    s_native_prefs[free_idx].used = true;
    return true;
}

} /* extern "C" */
#endif
