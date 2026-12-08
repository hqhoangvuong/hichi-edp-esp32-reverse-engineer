#pragma once

// An airport's current weather (METAR) from aviationweather.gov, merged into
// the Open-Meteo forecast: temperature, and thunder, rain, drizzle or fog
// (docs/superpowers/specs/2026-12-03-airport-weather-design.md). Plain C.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "station_forecast.h"
#include "station_icons.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { STATION_METAR_MAX_AGE_S = 90 * 60, STATION_METAR_MAX_FUTURE_S = 5 * 60 };

typedef struct {
    int64_t observed_utc;
    int8_t temp_c;
    bool has_sky;       // the report has thunder, rain, drizzle or fog
    station_sky_t sky;  // only with has_sky
} station_metar_t;

bool station_metar_airport_ok(const char *code);  // exactly four letters A-Z
// Writes the request URL; false for a bad code or when the URL does not fit.
bool station_metar_url(const char *airport, char *out, size_t size);
// Reads a weather string such as "-TSRA BR" (wx need not end in a NUL).
// False when it names nothing that counts; out is then untouched.
bool station_metar_sky(const char *wx, size_t len, station_sky_t *out);
// False for anything but a usable report of that airport, observed at most
// STATION_METAR_MAX_AGE_S before and STATION_METAR_MAX_FUTURE_S after now_utc;
// out is then untouched.
bool station_metar_parse(const char *json, size_t len, const char *airport, int64_t now_utc,
                         station_metar_t *out);
// The report's temperature, and its sky when it has one; otherwise a wet sky
// of Open-Meteo becomes Cloudy. Today's (at now_utc) high and low take in the
// report's temperature. The rest of f is kept.
void station_metar_apply(const station_metar_t *m, int64_t now_utc, station_forecast_t *f);

#ifdef __cplusplus
}
#endif
