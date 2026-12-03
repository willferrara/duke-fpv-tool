#include "i2c_devices.h"
#include <stdio.h>

/*
 * Modular FPV / UAV I2C Device Profile Table.
 * Contributors: add new 7-bit I2C addresses below to support additional
 * IMUs, barometers, magnetometers, power monitors, or OLED controllers.
 */
static const i2c_device_entry_t kI2cDevices[] = {
    { 0x0DU, "QMC5883L", "Mag",    "QMC5883L Mag" },
    { 0x1EU, "HMC5883L", "Mag",    "HMC5883L Mag" },
    { 0x3CU, "SSD1306",  "OLED",   "SSD1306 OLED" },
    { 0x3DU, "SSD1306",  "OLED",   "SSD1306 OLED" },
    { 0x40U, "INA219",   "Curr",   "INA219 Curr"  },
    { 0x50U, "AT24C",    "EEPROM", "AT24C EEPROM" },
    { 0x68U, "MPU6050",  "IMU",    "MPU6050 IMU"  },
    { 0x69U, "BMI270",   "IMU",    "BMI270 IMU"   },
    { 0x76U, "BMP280",   "Baro",   "BMP280 Baro"  },
    { 0x77U, "DPS310",   "Baro",   "DPS310 Baro"  }
};

#define I2C_DEVICE_COUNT (sizeof(kI2cDevices) / sizeof(kI2cDevices[0]))

const i2c_device_entry_t *i2c_profile_lookup(uint8_t addr) {
    size_t i;
    for (i = 0U; i < I2C_DEVICE_COUNT; i++) {
        if (kI2cDevices[i].addr == addr) {
            return &kI2cDevices[i];
        }
    }
    return NULL;
}

const char *i2c_profile_name(uint8_t addr) {
    const i2c_device_entry_t *entry = i2c_profile_lookup(addr);
    return entry ? entry->display_name : "Unknown I2C";
}

size_t i2c_profile_format(uint8_t addr, char *out, size_t out_cap) {
    const i2c_device_entry_t *entry;
    int written;
    if (!out || out_cap == 0U) {
        return 0U;
    }
    entry = i2c_profile_lookup(addr);
    if (entry != NULL) {
        written = snprintf(out, out_cap, "0x%02X %s",
                           (unsigned)addr, entry->display_name);
    } else {
        written = snprintf(out, out_cap, "0x%02X Unknown (0x%02X)",
                           (unsigned)addr, (unsigned)addr);
    }
    if (written < 0) {
        out[0] = '\0';
        return 0U;
    }
    if ((size_t)written >= out_cap) {
        return out_cap - 1U;
    }
    return (size_t)written;
}

size_t i2c_profile_count(void) {
    return I2C_DEVICE_COUNT;
}

const i2c_device_entry_t *i2c_profile_get(size_t index) {
    if (index >= I2C_DEVICE_COUNT) {
        return NULL;
    }
    return &kI2cDevices[index];
}
