#pragma once

// The station screen (layout A of the design): weather strip, month grid with
// holidays and birthdays, bottom bar. Plain C on hichi_gfx.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "hichi_gfx.h"
#include "station_events.h"
#include "station_icons.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    STATION_WEATHER_NONE,      // no data yet
    STATION_WEATHER_CURRENT,   // current conditions and today's range
    STATION_WEATHER_TOMORROW,  // evening screen: tomorrow's forecast
} station_weather_mode_t;

typedef struct {
    station_weather_mode_t mode;
    bool stale;                            // fetched more than 2 h ago
    station_date_t fetched_date;           // local date of the fetch
    uint8_t fetched_hour, fetched_minute;  // local time of the fetch
    int8_t temp_c;                         // current temperature (CURRENT only)
    int8_t high_c, low_c;                  // today's (CURRENT) or tomorrow's (TOMORROW)
    uint8_t rain_pct;
    station_sky_t sky;
    char place[24];                        // UTF-8 city name
} station_weather_t;

typedef struct {
    bool available;
    int16_t temp_c10;  // tenths of a degree Celsius
    uint8_t humidity_pct;
} station_indoor_t;

typedef struct {
    char big[12];        // large temperature, e.g. "22°" or "−3°" (U+2212)
    char condition[24];  // sky text
    char line1[24];
    char line2[32];
    char line3[40];
    bool line3_red;      // stale data
} station_weather_lines_t;

// "Tuesday 1 · Week 49"
void station_header_text(station_date_t d, char *out, size_t size);
// "DECEMBER 2026"
void station_month_title(int year, int month, char *out, size_t size);
// "Today: X", "Tomorrow: X", "Next: X in N days"; NULL gives "".
void station_bar_text(const station_next_event_t *e, char *out, size_t size);
// Stale data shows its fetch time, and its date when that is not today.
void station_weather_lines(const station_weather_t *w, station_date_t today,
                           station_weather_lines_t *out);
// "25.4°" and "Humidity 62%"; empty strings when not available.
void station_indoor_texts(const station_indoor_t *in, char *temp, size_t temp_size, char *humidity,
                          size_t humidity_size);
// text, or as many whole UTF-8 characters as fit followed by "…".
void station_fit_label(const hichi_font_t *font, const char *text, int max_width, char *out,
                       size_t size);

enum { STATION_GRID_TOP = 100, STATION_GRID_BOTTOM = 270 };

int station_grid_rows(int year, int month);  // 4..6 Monday-first weeks
void station_grid_cell(int year, int month, int day, int *x, int *y, int *w, int *h);

typedef struct {
    station_date_t today;
    uint8_t hour, minute;  // local time of this update
    station_weather_t weather;
    station_indoor_t indoor;
    station_power_t power;
    uint32_t holiday_mask;
    const station_birthday_t *birthdays;
    size_t birthday_count;
} station_screen_t;

// Draws the whole 400 x 300 frame.
void station_screen_draw(const station_screen_t *s, uint8_t frame[HICHI_GFX_FRAME_BYTES]);

// "Clock not set" notice and its two detail lines; configured: Wi-Fi is set up.
void station_clock_not_set_texts(bool configured, const char **title, const char **line1,
                                 const char **line2);
// Full-screen notice shown instead of the calendar while the time is unknown:
// title centred in bold 20 px on y 120..150, detail lines below, power icon in
// the bottom bar. No date anywhere.
void station_clock_not_set_draw(bool configured, const station_power_t *power,
                                uint8_t frame[HICHI_GFX_FRAME_BYTES]);

#ifdef __cplusplus
}
#endif
