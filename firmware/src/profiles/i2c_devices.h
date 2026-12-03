#ifndef DUKE_FPV_PROFILES_I2C_DEVICES_H
#define DUKE_FPV_PROFILES_I2C_DEVICES_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint8_t addr;
    const char *chip;
    const char *category;
    const char *display_name;
} i2c_device_entry_t;

/* Lookup a known FPV/UAV I2C device by 7-bit address (returns NULL if unknown) */
const i2c_device_entry_t *i2c_profile_lookup(uint8_t addr);

/* Lookup a known FPV/UAV I2C device by chip name (e.g. "ICM42688", "VL53L1X") */
const i2c_device_entry_t *i2c_profile_lookup_by_chip(const char *chip);

/* Returns display name (e.g. "MPU6050 IMU") or "Unknown I2C" for unknown addresses */
const char *i2c_profile_name(uint8_t addr);

/* Formats "0x68 MPU6050 IMU" or "0x42 Unknown (0x42)" into out buffer */
size_t i2c_profile_format(uint8_t addr, char *out, size_t out_cap);

/* Table introspection for contributors and automated tests */
size_t i2c_profile_count(void);
const i2c_device_entry_t *i2c_profile_get(size_t index);

#ifdef __cplusplus
}
#endif

#endif /* DUKE_FPV_PROFILES_I2C_DEVICES_H */
