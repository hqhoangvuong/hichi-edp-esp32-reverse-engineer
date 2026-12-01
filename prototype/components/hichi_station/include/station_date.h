#pragma once

// Gregorian calendar dates for the station screen. Plain C, no ESP-IDF.
// Weeks start on Monday; week numbers follow ISO 8601.

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int16_t year;
    uint8_t month;  // 1..12
    uint8_t day;    // 1..31
} station_date_t;

bool station_is_leap_year(int year);
int station_days_in_month(int year, int month);  // 28..31
// Days since 1970-01-01 (negative before it), proleptic Gregorian.
int32_t station_days_from_civil(station_date_t d);
station_date_t station_civil_from_days(int32_t days);
station_date_t station_add_days(station_date_t d, int32_t n);
bool station_date_equal(station_date_t a, station_date_t b);
int station_weekday(station_date_t d);   // 0 = Monday ... 6 = Sunday
int station_iso_week(station_date_t d);  // 1..53

#ifdef __cplusplus
}
#endif
