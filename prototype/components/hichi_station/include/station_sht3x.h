#pragma once

// Sensirion SHT3x temperature and humidity sensor (spec 5.4; the owner's module,
// 2026-12-02). Commands, timing, CRC and formulas from the datasheet SHT3x-DIS
// v0.93 (May 2015, preliminary). Plain C on station_i2c_t.

#include <stddef.h>
#include <stdint.h>

#include "station_i2c.h"
#include "station_screen.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    STATION_SHT3X_ADDRESS = 0x44,      // ADDR pin low (the usual module wiring)
    STATION_SHT3X_ADDRESS_ALT = 0x45,  // ADDR pin high
};

typedef enum {
    STATION_SHT3X_OK,
    STATION_SHT3X_ABSENT,  // no answer at either address
    STATION_SHT3X_BUSY,
    STATION_SHT3X_BAD_CRC,
    STATION_SHT3X_OUT_OF_RANGE,  // outside the sensor's -40..125 C
} station_sht3x_status_t;

// "ok", "absent", "busy", "bad crc", "out of range"
const char *station_sht3x_status_text(station_sht3x_status_t s);
uint8_t station_sht3x_crc(const uint8_t *data, size_t len);
// One high-repeatability measurement, at 0x44 or else 0x45. offset_c10 (tenths
// of a degree) is added after the range check. out->available is true only for
// STATION_SHT3X_OK.
station_sht3x_status_t station_sht3x_read(const station_i2c_t *bus, int16_t offset_c10,
                                          station_indoor_t *out);

// The sensor's own reading in tenths of a degree, without the display offset:
// what the panel's temperature limit looks at.
int16_t station_indoor_sensor_c10(const station_indoor_t *in, int16_t offset_c10);

#ifdef __cplusplus
}
#endif
