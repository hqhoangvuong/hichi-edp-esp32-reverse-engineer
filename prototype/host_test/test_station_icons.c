// Host tests for hichi_station weather and battery icons.

#include <stdio.h>
#include <string.h>

#include "check.h"
#include "station_icons.h"

int check_failures;

static uint8_t frame[HICHI_GFX_FRAME_BYTES];

static void clear(hichi_gfx_t *g)
{
    hichi_gfx_init(g, frame);
    hichi_gfx_clear(g, HICHI_WHITE);
}

// Counts pixels of each colour inside the box and checks nothing outside it
// changed from white.
static void census(const hichi_gfx_t *g, int x, int y, int w, int h, int counts[4])
{
    memset(counts, 0, 4 * sizeof(counts[0]));
    for (int py = 0; py < HICHI_GFX_HEIGHT; ++py) {
        for (int px = 0; px < HICHI_GFX_WIDTH; ++px) {
            const hichi_color_t c = hichi_gfx_get_pixel(g, px, py);
            const int inside = px >= x && px < x + w && py >= y && py < y + h;
            if (inside) {
                ++counts[c];
            } else if (c != HICHI_WHITE) {
                CHECK(!"pixel drawn outside the box");
                return;
            }
        }
    }
}

static void test_sky_texts(void)
{
    const char *expected[STATION_SKY_COUNT] = {"Clear", "Partly cloudy", "Cloudy", "Fog",
                                               "Drizzle", "Rain", "Thunderstorm"};
    for (int s = 0; s < STATION_SKY_COUNT; ++s) {
        CHECK(strcmp(station_sky_text((station_sky_t)s), expected[s]) == 0);
    }
}

static void test_icons_stay_in_box(void)
{
    const int sizes[] = {30, 48};
    for (int s = 0; s < STATION_SKY_COUNT; ++s) {
        for (size_t i = 0; i < 2; ++i) {
            hichi_gfx_t g;
            int counts[4];
            clear(&g);
            station_icon_draw(&g, (station_sky_t)s, 100, 100, sizes[i]);
            census(&g, 100, 100, sizes[i], sizes[i], counts);
            CHECK(counts[HICHI_BLACK] > 0);
        }
    }
}

static void test_icon_colours(void)
{
    for (int s = 0; s < STATION_SKY_COUNT; ++s) {
        hichi_gfx_t g;
        int counts[4];
        clear(&g);
        station_icon_draw(&g, (station_sky_t)s, 100, 100, 48);
        census(&g, 100, 100, 48, 48, counts);
        switch ((station_sky_t)s) {
        case STATION_SKY_CLEAR:
        case STATION_SKY_PARTLY_CLOUDY:
            CHECK(counts[HICHI_YELLOW] > 0);
            break;
        case STATION_SKY_THUNDER:
            CHECK(counts[HICHI_RED] > 0);
            break;
        default:
            CHECK_EQ_INT(counts[HICHI_YELLOW], 0);
            CHECK_EQ_INT(counts[HICHI_RED], 0);
            break;
        }
    }
}

static void test_battery_stays_in_box(void)
{
    const station_power_t cases[] = {{false, 0}, {false, 50}, {false, 100}, {true, 0}};
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        hichi_gfx_t g;
        int counts[4];
        clear(&g);
        station_battery_draw(&g, 300, 280, &cases[i], HICHI_BLACK);
        census(&g, 300, 280, 18, 9, counts);
        CHECK(counts[HICHI_BLACK] > 0);
        CHECK_EQ_INT(counts[HICHI_YELLOW] + counts[HICHI_RED], 0);
    }
}

int main(void)
{
    test_sky_texts();
    test_icons_stay_in_box();
    test_icon_colours();
    test_battery_stays_in_box();
    if (check_failures != 0) {
        fprintf(stderr, "test_station_icons: %d check(s) failed\n", check_failures);
        return 1;
    }
    printf("test_station_icons: all checks passed\n");
    return 0;
}
