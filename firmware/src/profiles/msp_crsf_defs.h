#ifndef DUKE_FPV_PROFILES_MSP_CRSF_DEFS_H
#define DUKE_FPV_PROFILES_MSP_CRSF_DEFS_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ==================== MSP v1 / v2 Command IDs ==================== */
#define MSP_V1_SYNC_0               '$'
#define MSP_V1_SYNC_1               'M'
#define MSP_V2_SYNC_1               'X'

/* Standard Betaflight / INAV MSP v1 command IDs */
#define MSP_CMD_API_VERSION         1U
#define MSP_CMD_FC_VARIANT          2U
#define MSP_CMD_FC_VERSION          3U
#define MSP_CMD_REBOOT              68U
#define MSP_CMD_VTX_CONFIG          88U
#define MSP_CMD_SET_VTX_CONFIG      89U
#define MSP_CMD_STATUS              101U
#define MSP_CMD_ATTITUDE            108U
#define MSP_CMD_ANALOG              110U
#define MSP_CMD_PID                 112U
#define MSP_CMD_SET_PID             202U
#define MSP_CMD_EEPROM_WRITE        250U

/* Standard MSP v2 extended command IDs */
#define MSP2_COMMON_SERIAL_CONFIG   0x1009U
#define MSP2_SENSOR_RANGEFINDER     0x1F01U
#define MSP2_INAV_STATUS            0x2000U
#define MSP2_BETAFLIGHT_BIND        0x3000U

#define MSP_MAX_PAYLOAD             64U

/* ==================== ExpressLRS / CRSF Constants ==================== */
#define CRSF_SYNC_BYTE              0xC8U
#define CRSF_ADDR_FC                0xC8U
#define CRSF_ADDR_HANDSET           0xEAU
#define CRSF_ADDR_TX                0xEEU

#define CRSF_FRAMETYPE_GPS          0x02U
#define CRSF_FRAMETYPE_BATTERY      0x08U
#define CRSF_FRAMETYPE_LINK_STATS   0x14U
#define CRSF_FRAMETYPE_RC_CHANNELS  0x16U
#define CRSF_FRAMETYPE_ATTITUDE     0x1EU
#define CRSF_FRAMETYPE_FLIGHT_MODE  0x21U
#define CRSF_FRAMETYPE_DEVICE_PING  0x28U

#define CRSF_MAX_FRAME_LEN          64U

/* ==================== VTX Band & Power Helpers ==================== */
#define VTX_BAND_COUNT              5U
#define VTX_CHANNEL_COUNT           8U
#define VTX_POWER_COUNT             5U

const char *vtx_band_label(uint8_t band_1based);
const char *vtx_band_name(uint8_t band_1based);
const char *vtx_power_label(uint8_t pwr_1based);
uint16_t vtx_band_freq_mhz(uint8_t band_1based, uint8_t ch_1based);

/* ==================== Protocol Label & Rate Helpers ==================== */
const char *msp_cmd_name(uint16_t cmd_id);
const char *crsf_frametype_name(uint8_t frame_type);
uint16_t crsf_rf_mode_hz(uint8_t rf_mode);

/* ==================== RF Link & Bench Health Grading (v0.4) ==================== */
typedef enum {
    LINK_GRADE_EXCELLENT = 0,
    LINK_GRADE_GOOD      = 1,
    LINK_GRADE_WEAK      = 2,
    LINK_GRADE_LOST      = 3
} link_grade_t;

link_grade_t crsf_grade_link(uint8_t lq_pct, int8_t rssi_dbm, int8_t snr_db, bool active);
const char *crsf_grade_label(link_grade_t grade);
int crsf_link_margin_db(int8_t rssi_dbm, uint16_t pkt_rate_hz);
const char *fpv_health_verdict(uint8_t score_pct, bool has_critical_fault);

/* ==================== FPV Rate / PID Profile Presets ==================== */
typedef struct {
    const char *name;
    uint16_t max_deg_s;
    uint8_t rc_rate;
    uint8_t super_rate;
    uint8_t expo;
    uint8_t pid_p;
    uint8_t pid_i;
    uint8_t pid_d;
} fpv_rate_preset_t;

size_t fpv_rate_preset_count(void);
const fpv_rate_preset_t *fpv_rate_preset_get(size_t index);
const fpv_rate_preset_t *fpv_rate_preset_find(const char *name);

#ifdef __cplusplus
}
#endif

#endif /* DUKE_FPV_PROFILES_MSP_CRSF_DEFS_H */
