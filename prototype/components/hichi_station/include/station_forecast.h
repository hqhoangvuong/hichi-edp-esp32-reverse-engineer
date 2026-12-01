#pragma once

// Open-Meteo forecast for the station (spec 5.6): request URL, reply parser
// and the mapping from WMO weather codes to the station's sky icons. Plain C.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "station_date.h"
#include "station_icons.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    station_date_t day[2];       // local dates of daily[0] and daily[1]
    int8_t high_c[2], low_c[2];  // rounded half away from zero
    uint8_t rain_pct[2];         // precipitation_probability_max; null -> 0
    station_sky_t sky[2];
    int8_t temp_c;               // current temperature_2m, rounded
    station_sky_t sky_now;       // current weather_code
} station_forecast_t;

station_sky_t station_sky_from_wmo(int code);
// Writes the request URL; false when latitude/longitude are not plain decimal
// numbers ([-]digits[.digits]) or the URL does not fit.
bool station_forecast_url(const char *latitude, const char *longitude, char *out, size_t size);
// False for anything but a complete reply with both days; out is then untouched.
bool station_forecast_parse(const char *json, size_t len, station_forecast_t *out);

#ifdef __cplusplus
}
#endif
