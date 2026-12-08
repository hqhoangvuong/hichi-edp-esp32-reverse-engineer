#pragma once

// What the owner sets from the phone (spec 5.7), and its saved form. Plain C.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "station_events.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    STATION_BIRTHDAYS_MAX = 30,
    STATION_SETTINGS_BLOB_MAX = 800,  // the largest encoding is 760 bytes
};

typedef struct {
    char ssid[33];      // empty: Wi-Fi is not set up
    char password[64];  // empty: open network
    char place[24];
    char latitude[12], longitude[12];  // plain decimal degrees
    char airport[5];  // ICAO code such as "VVTS" for the current weather; empty: off
    uint8_t start_hour, end_hour;      // first and last update of the day
    int16_t temp_offset_c10;
    uint32_t holiday_mask;  // bit = 1 << station_holiday_t
    uint8_t birthday_count;
    station_birthday_t birthdays[STATION_BIRTHDAYS_MAX];
} station_settings_t;

typedef struct {
    const char *name, *latitude, *longitude;
} station_city_t;

// Not configured; Hanoi, 6-23 h, no offset, all holidays, no birthdays.
void station_settings_default(station_settings_t *s);
bool station_settings_configured(const station_settings_t *s);
// NULL when valid, else a short English message naming the field.
const char *station_settings_check(const station_settings_t *s);
// Versioned, explicit layout. Returns the length, 0 when out is too small.
size_t station_settings_encode(const station_settings_t *s, uint8_t *out, size_t size);
// False and out untouched for another version, a wrong length or an invalid
// field.
bool station_settings_decode(const uint8_t *data, size_t len, station_settings_t *out);
// Vietnamese cities offered on the page; coordinates from Open-Meteo's
// geocoder (2026-12-02).
const station_city_t *station_cities(size_t *count);

#ifdef __cplusplus
}
#endif
