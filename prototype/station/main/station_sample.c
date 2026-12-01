#include <stdio.h>
#include <string.h>

#include "station_sample.h"

static const station_birthday_t SAMPLE_BIRTHDAYS[] = {
    {"Mom", 12, 14, 0},
    {"An", 12, 28, 0},
};

void station_sample_model(station_screen_t *out)
{
    memset(out, 0, sizeof(*out));
    out->today = (station_date_t){2026, 12, 1};
    out->hour = 14;
    out->minute = 0;
    out->weather = (station_weather_t){
        .mode = STATION_WEATHER_CURRENT,
        .fetched_date = {2026, 12, 1},
        .fetched_hour = 14,
        .temp_c = 22,
        .high_c = 24,
        .low_c = 17,
        .rain_pct = 20,
        .sky = STATION_SKY_PARTLY_CLOUDY,
    };
    snprintf(out->weather.place, sizeof(out->weather.place), "Hanoi");
    out->indoor = (station_indoor_t){true, 254, 62};
    out->power = (station_power_t){.external = true};
    out->holiday_mask = STATION_HOLIDAYS_ALL;
    out->birthdays = SAMPLE_BIRTHDAYS;
    out->birthday_count = sizeof(SAMPLE_BIRTHDAYS) / sizeof(SAMPLE_BIRTHDAYS[0]);
}
