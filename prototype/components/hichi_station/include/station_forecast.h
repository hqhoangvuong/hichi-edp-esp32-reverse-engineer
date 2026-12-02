#pragma once

// Open-Meteo forecast for the station (spec 5.6): request URL, reply parser
// and the mapping from WMO weather codes to the station's sky icons. Plain C.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "station_date.h"
#include "station_icons.h"
#include "station_schedule.h"
#include "station_screen.h"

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

enum { STATION_STALE_AFTER_S = 2 * 3600 };

typedef struct {
    bool valid;
    int64_t fetched_utc;
    station_forecast_t forecast;
} station_weather_cache_t;  // kept in RTC memory by the app

// The strip's weather for the update at now_utc. evening selects tomorrow's
// forecast (station_next_t.last_of_day). Uses the forecast day that matches
// the target date, or mode NONE when there is none. place is copied (cut to fit).
void station_weather_build(const station_weather_cache_t *cache, int64_t now_utc, bool evening,
                           const char *place, station_weather_t *out);

#ifdef __cplusplus
}
#endif
