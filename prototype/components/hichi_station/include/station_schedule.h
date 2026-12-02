#pragma once

// Vietnam local time (UTC+7, no daylight saving) and the hourly wake schedule.
// Plain C: the app passes time(NULL); nothing here reads the C library's TZ.

#include <stdbool.h>
#include <stdint.h>

#include "station_date.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    STATION_UTC_OFFSET_S = 7 * 3600,
    STATION_WAKE_GUARD_S = 300,  // a wake this close before the hour counts as that hour
};
#define STATION_CLOCK_VALID_FROM 1767225600LL  // 2026-01-01T00:00:00Z

typedef struct {
    station_date_t date;
    uint8_t hour, minute, second;
} station_local_t;

typedef struct {
    uint8_t start_hour, end_hour;  // first and last update of the day; valid when start < end <= 23
} station_hours_t;

typedef struct {
    int64_t wake_utc;
    bool last_of_day;  // the wake is on a later local date: show tomorrow's forecast now
} station_next_t;

station_local_t station_local_from_utc(int64_t utc_s);
bool station_clock_valid(int64_t utc_s);
// First full local hour h with h > now + STATION_WAKE_GUARD_S whose hour lies in
// [start_hour, end_hour]; otherwise start_hour on the next possible day.
// Invalid hours fall back to 06..23.
station_next_t station_next_wake(int64_t now_utc, station_hours_t hours);
// Seconds to wait when now is at most STATION_WAKE_GUARD_S before a full local
// hour in [start_hour, end_hour], so that an early timer wake draws that hour;
// otherwise 0. Invalid hours fall back to 06..23.
int station_early_wake_wait_s(int64_t now_utc, station_hours_t hours);
// True when the clock is invalid, there was no sync yet (last_sync_utc == 0) or
// the last sync was on an earlier local date.
bool station_time_sync_due(int64_t now_utc, int64_t last_sync_utc);

#ifdef __cplusplus
}
#endif
