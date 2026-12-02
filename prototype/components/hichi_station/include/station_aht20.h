#pragma once

// AHT20 temperature and humidity sensor (spec 5.4). Commands, timing and CRC
// from the ASAIR "AHT20 Product manuals" V1.0 (2020). Plain C on station_i2c_t.

#include <stddef.h>
#include <stdint.h>

#include "station_i2c.h"
#include "station_screen.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { STATION_AHT20_ADDRESS = 0x38 };

typedef enum {
    STATION_AHT20_OK,
    STATION_AHT20_ABSENT,  // no answer on the bus
    STATION_AHT20_NOT_CALIBRATED,
    STATION_AHT20_BUSY,
    STATION_AHT20_BAD_CRC,
    STATION_AHT20_OUT_OF_RANGE,  // outside the sensor's -40..85 C
} station_aht20_status_t;

// "ok", "absent", "not calibrated", "busy", "bad crc", "out of range"
const char *station_aht20_status_text(station_aht20_status_t s);
uint8_t station_aht20_crc(const uint8_t *data, size_t len);
// Call at least 40 ms after power-on. offset_c10 (tenths of a degree) is added
// after the range check. out->available is true only for STATION_AHT20_OK.
station_aht20_status_t station_aht20_read(const station_i2c_t *bus, int16_t offset_c10,
                                          station_indoor_t *out);

#ifdef __cplusplus
}
#endif
