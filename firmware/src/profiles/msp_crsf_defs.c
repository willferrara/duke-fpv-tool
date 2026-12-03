#include "msp_crsf_defs.h"

static const char *kVtxBandShort[VTX_BAND_COUNT] = { "A", "B", "E", "F", "R" };

static const char *kVtxBandFull[VTX_BAND_COUNT] = {
    "Boscam A",
    "Boscam B",
    "Boscam E",
    "FatShark",
    "Raceband"
};

static const char *kVtxPowerLabels[VTX_POWER_COUNT] = {
    "25mW",
    "100mW",
    "200mW",
    "400mW",
    "800mW"
};

static const uint16_t kVtxFreqTable[VTX_BAND_COUNT][VTX_CHANNEL_COUNT] = {
    { 5865U, 5845U, 5825U, 5805U, 5785U, 5765U, 5745U, 5725U }, /* A */
    { 5733U, 5752U, 5771U, 5790U, 5809U, 5828U, 5847U, 5866U }, /* B */
    { 5705U, 5685U, 5665U, 5645U, 5885U, 5905U, 5925U, 5945U }, /* E */
    { 5740U, 5760U, 5780U, 5800U, 5820U, 5840U, 5860U, 5880U }, /* F */
    { 5658U, 5695U, 5732U, 5769U, 5806U, 5843U, 5880U, 5917U }  /* R */
};

static const uint16_t kCrsfRfRates[8] = {
    4U, 50U, 150U, 250U, 500U, 1000U, 333U, 100U
};

static const fpv_rate_preset_t kRatePresets[] = {
    { "Cinewhoop", 380U,  85U, 55U, 25U, 42U, 85U, 28U },
    { "Freestyle", 670U, 100U, 70U, 15U, 45U, 80U, 30U },
    { "Race",      530U, 110U, 60U,  5U, 50U, 75U, 34U },
    { "LongRange", 420U,  90U, 58U, 20U, 40U, 88U, 26U }
};

#define RATE_PRESET_COUNT (sizeof(kRatePresets) / sizeof(kRatePresets[0]))

const char *vtx_band_label(uint8_t band_1based) {
    if (band_1based < 1U || band_1based > VTX_BAND_COUNT) {
        return "?";
    }
    return kVtxBandShort[band_1based - 1U];
}

const char *vtx_band_name(uint8_t band_1based) {
    if (band_1based < 1U || band_1based > VTX_BAND_COUNT) {
        return "Unknown";
    }
    return kVtxBandFull[band_1based - 1U];
}

const char *vtx_power_label(uint8_t pwr_1based) {
    if (pwr_1based < 1U || pwr_1based > VTX_POWER_COUNT) {
        return "UNK";
    }
    return kVtxPowerLabels[pwr_1based - 1U];
}

uint16_t vtx_band_freq_mhz(uint8_t band_1based, uint8_t ch_1based) {
    if (band_1based < 1U || band_1based > VTX_BAND_COUNT ||
        ch_1based < 1U || ch_1based > VTX_CHANNEL_COUNT) {
        return 0U;
    }
    return kVtxFreqTable[band_1based - 1U][ch_1based - 1U];
}

const char *msp_cmd_name(uint16_t cmd_id) {
    switch (cmd_id) {
    case MSP_CMD_API_VERSION:       return "API_VERSION";
    case MSP_CMD_FC_VARIANT:        return "FC_VARIANT";
    case MSP_CMD_FC_VERSION:        return "FC_VERSION";
    case MSP_CMD_REBOOT:            return "REBOOT";
    case MSP_CMD_VTX_CONFIG:        return "VTX_CONFIG";
    case MSP_CMD_SET_VTX_CONFIG:    return "SET_VTX_CONFIG";
    case MSP_CMD_STATUS:            return "STATUS";
    case MSP_CMD_ATTITUDE:          return "ATTITUDE";
    case MSP_CMD_ANALOG:            return "ANALOG";
    case MSP_CMD_PID:               return "PID";
    case MSP_CMD_SET_PID:           return "SET_PID";
    case MSP_CMD_EEPROM_WRITE:      return "EEPROM_WRITE";
    case MSP2_COMMON_SERIAL_CONFIG: return "MSP2_SERIAL_CFG";
    case MSP2_SENSOR_RANGEFINDER:   return "MSP2_RANGEFINDER";
    case MSP2_INAV_STATUS:          return "MSP2_INAV_STATUS";
    case MSP2_BETAFLIGHT_BIND:      return "MSP2_BF_BIND";
    default:                        return "MSP_UNKNOWN";
    }
}

const char *crsf_frametype_name(uint8_t frame_type) {
    switch (frame_type) {
    case CRSF_FRAMETYPE_GPS:         return "GPS";
    case CRSF_FRAMETYPE_BATTERY:     return "BATTERY";
    case CRSF_FRAMETYPE_LINK_STATS:  return "LINK_STATS";
    case CRSF_FRAMETYPE_RC_CHANNELS: return "RC_CHANNELS";
    case CRSF_FRAMETYPE_ATTITUDE:    return "ATTITUDE";
    case CRSF_FRAMETYPE_FLIGHT_MODE: return "FLIGHT_MODE";
    case CRSF_FRAMETYPE_DEVICE_PING: return "DEVICE_PING";
    default:                         return "CRSF_UNKNOWN";
    }
}

uint16_t crsf_rf_mode_hz(uint8_t rf_mode) {
    return (rf_mode < 8U) ? kCrsfRfRates[rf_mode] : 250U;
}

size_t fpv_rate_preset_count(void) {
    return RATE_PRESET_COUNT;
}

const fpv_rate_preset_t *fpv_rate_preset_get(size_t index) {
    if (index >= RATE_PRESET_COUNT) {
        return NULL;
    }
    return &kRatePresets[index];
}
