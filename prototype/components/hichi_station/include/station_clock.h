#pragma once

// Which clock the station believes at a wake (spec 5.3), and whether to ask
// the internet. Plain C.

#include <stdbool.h>
#include <stdint.h>

#include "station_ds3231.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    STATION_CLOCK_RTC,      // the DS3231
    STATION_CLOCK_SYSTEM,   // the ESP32's own clock, still running from an earlier wake
    STATION_CLOCK_UNKNOWN,  // no date may be shown
} station_clock_source_t;

typedef struct {
    station_clock_source_t source;
    int64_t utc_s;  // 0 when unknown
    bool sync_now;  // ask the internet this wake
} station_clock_t;

// The DS3231 when it is OK, else the system clock when valid, else unknown.
// An OK DS3231 counts as invalid when rtc_suspect (its last write failed) or
// when it is more than 2 s before the last internet sync.
// sync_now: unknown, or the DS3231 is stopped or invalid (so that it gets
// repaired), or station_time_sync_due().
station_clock_t station_clock_decide(station_rtc_status_t rtc, int64_t rtc_utc, bool rtc_suspect,
                                     int64_t system_utc, int64_t last_sync_utc);
// For the bus soak test: a time read elapsed_s after another is right within 2 s.
bool station_clock_advance_ok(int64_t before_utc, int64_t after_utc, int64_t elapsed_s);

#ifdef __cplusplus
}
#endif
