#ifndef DUKE_FPV_MOCK_DRONE_H
#define DUKE_FPV_MOCK_DRONE_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "../firmware/src/hal/hal.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MOCK_SCEN_NOMINAL   = 0,
    MOCK_SCEN_LOW_SAG   = 1,
    MOCK_SCEN_RSSI_FADE = 2,
    MOCK_SCEN_SHORT     = 3,
    MOCK_SCEN_I2C_FAULT = 4,
    MOCK_SCEN_FC_SILENT = 5,
    MOCK_SCEN_COUNT     = 6
} mock_scenario_t;

void mock_drone_init(void);
void mock_drone_reset(void);
void mock_drone_tick(uint32_t now_ms);

/* HAL backend hooks */
size_t mock_drone_msp_tx(const uint8_t *buf, size_t len);
size_t mock_drone_msp_rx(uint8_t *buf, size_t max_len);
size_t mock_drone_crsf_rx(uint8_t *buf, size_t max_len);
void mock_drone_set_pwm(uint16_t us, uint16_t freq_hz, bool enabled);
uint32_t mock_drone_get_vbat_mv(void);
uint16_t mock_drone_get_continuity_ohm(void);
bool mock_drone_i2c_probe(uint8_t addr);
void mock_drone_uart_sniff(hal_uart_sniff_t *out);
uint32_t mock_drone_get_cycles(void);
void mock_drone_set_cycles(uint32_t cycles);
bool mock_drone_load_settings(hal_settings_t *out);
void mock_drone_save_settings(const hal_settings_t *in);
bool mock_drone_prefs_load_u32(const char *key, uint32_t *out_val);
bool mock_drone_prefs_save_u32(const char *key, uint32_t val);

/* Live event & fault scenario injectors (Win32 cockpit & automated tests) */
void mock_drone_set_cells(uint8_t cells);
void mock_drone_set_vbat_mv(uint32_t mv);
void mock_drone_toggle_short(void);
void mock_drone_set_short(bool shorted);
void mock_drone_toggle_rssi_fade(void);
void mock_drone_set_sag_mode(bool sag_on);
void mock_drone_toggle_sag_mode(void);
void mock_drone_set_i2c_fault(bool fault_on);
void mock_drone_toggle_i2c_fault(void);
void mock_drone_set_crsf_enabled(bool enabled);
void mock_drone_set_msp_enabled(bool enabled);
void mock_drone_toggle_msp_enabled(void);
void mock_drone_set_scenario(mock_scenario_t scen);
mock_scenario_t mock_drone_get_scenario(void);
const char *mock_drone_get_scenario_name(void);

uint16_t mock_drone_get_pwm_us(void);
bool mock_drone_get_pwm_enabled(void);
uint32_t mock_drone_get_eeprom_writes(void);

#ifdef __cplusplus
}
#endif

#endif /* DUKE_FPV_MOCK_DRONE_H */
