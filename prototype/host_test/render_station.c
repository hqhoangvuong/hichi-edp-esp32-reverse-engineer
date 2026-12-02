// Renders station screens to raw 30,000-byte frames for tools/epd-preview.html.
// Usage: render_station <output-directory>

#include <stdio.h>
#include <string.h>

#include "station_sample.h"
#include "station_screen.h"

static uint8_t frame[HICHI_GFX_FRAME_BYTES];

static int render(const char *dir, const char *name, const station_screen_t *s)
{
    station_screen_draw(s, frame);
    char path[512];
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    FILE *out = fopen(path, "wb");
    if (out == NULL || fwrite(frame, 1, sizeof(frame), out) != sizeof(frame)) {
        perror(path);
        if (out != NULL) {
            fclose(out);
        }
        return 1;
    }
    fclose(out);
    printf("wrote %s\n", path);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: %s <output-directory>\n", argv[0]);
        return 2;
    }
    const char *dir = argv[1];
    int failed = 0;
    station_screen_t s;

    station_sample_model(&s);
    failed |= render(dir, "station_sample.bin", &s);

    station_sample_model(&s);
    s.today = (station_date_t){2026, 12, 25};
    failed |= render(dir, "station_today_holiday.bin", &s);

    station_sample_model(&s);
    s.weather.stale = true;
    s.weather.fetched_hour = 11;
    s.weather.fetched_minute = 0;
    failed |= render(dir, "station_stale.bin", &s);

    s.weather.fetched_date = (station_date_t){2026, 11, 30};
    s.indoor.humidity_pct = 100;  // widest humidity text next to the longest line 3
    failed |= render(dir, "station_stale_yesterday.bin", &s);

    station_sample_model(&s);
    s.hour = 23;
    s.weather.mode = STATION_WEATHER_TOMORROW;
    s.weather.sky = STATION_SKY_RAIN;
    s.weather.high_c = 23;
    s.weather.low_c = 16;
    s.weather.rain_pct = 70;
    failed |= render(dir, "station_tomorrow.bin", &s);

    station_sample_model(&s);
    s.weather.mode = STATION_WEATHER_NONE;
    s.indoor.available = false;
    failed |= render(dir, "station_no_weather.bin", &s);

    static const station_birthday_t march[] = {{"Lan", 3, 8, 0}};
    station_sample_model(&s);
    s.today = (station_date_t){2026, 3, 31};
    s.birthdays = march;
    s.birthday_count = 1;
    failed |= render(dir, "station_six_rows.bin", &s);

    station_sample_model(&s);
    s.today = (station_date_t){2027, 2, 3};
    failed |= render(dir, "station_four_rows.bin", &s);

    station_power_t power = {.external = true};
    station_clock_not_set_draw(&power, frame);
    char path[512];
    snprintf(path, sizeof(path), "%s/station_clock_not_set.bin", dir);
    FILE *out = fopen(path, "wb");
    if (out == NULL || fwrite(frame, 1, sizeof(frame), out) != sizeof(frame)) {
        perror(path);
        failed = 1;
    } else {
        printf("wrote %s\n", path);
    }
    if (out != NULL) {
        fclose(out);
    }
    return failed;
}
