#pragma once

// Weather and battery icons for the station screen, drawn with hichi_gfx.

#include <stdbool.h>
#include <stdint.h>

#include "hichi_gfx.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    STATION_SKY_CLEAR,
    STATION_SKY_PARTLY_CLOUDY,
    STATION_SKY_CLOUDY,
    STATION_SKY_FOG,
    STATION_SKY_DRIZZLE,
    STATION_SKY_RAIN,
    STATION_SKY_THUNDER,
    STATION_SKY_COUNT
} station_sky_t;

// "Clear", "Partly cloudy", "Cloudy", "Fog", "Drizzle", "Rain", "Thunderstorm".
const char *station_sky_text(station_sky_t sky);

// Draws inside [x, x + size) x [y, y + size): black outlines, yellow sun,
// white cloud, red lightning.
void station_icon_draw(hichi_gfx_t *g, station_sky_t sky, int x, int y, int size);

typedef struct {
    bool external;    // powered from USB or a charger: draws a bolt
    uint8_t percent;  // 0..100, ignored when external
} station_power_t;

// 18 x 9 battery outline at (x, y) in one colour, filled by percent.
void station_battery_draw(hichi_gfx_t *g, int x, int y, const station_power_t *power,
                          hichi_color_t color);

#ifdef __cplusplus
}
#endif
