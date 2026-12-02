#pragma once

// DS3231 real-time clock, holding UTC (spec 5.3). Registers from the Maxim
// datasheet 19-5170 Rev 10. Plain C on station_i2c_t.

#include <stdbool.h>
#include <stdint.h>

#include "station_i2c.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { STATION_DS3231_ADDRESS = 0x68 };

typedef enum {
    STATION_RTC_OK,
    STATION_RTC_ABSENT,   // no answer on the bus
    STATION_RTC_STOPPED,  // oscillator-stop flag: the time was lost
    STATION_RTC_INVALID,  // not BCD, 12-hour mode, century bit, bad date, year outside 2026..2060
} station_rtc_status_t;

// "ok", "absent", "stopped", "invalid"
const char *station_rtc_status_text(station_rtc_status_t s);
// *utc_s is written only for STATION_RTC_OK. Stopped wins over invalid.
station_rtc_status_t station_ds3231_read(const station_i2c_t *bus, int64_t *utc_s);
// Sets UTC, clears the stop flag, keeps the oscillator on from the coin cell,
// turns the 32 kHz output off and reads back, up to three times. False when
// the read-back is never OK and within 2 s of utc_s: the DS3231 may then hold a
// wrong time that reads as OK. Also false when utc_s is outside 2026..2060
// (then nothing is written).
bool station_ds3231_write(const station_i2c_t *bus, int64_t utc_s);

#ifdef __cplusplus
}
#endif
