#include "station_icons.h"

const char *station_sky_text(station_sky_t sky)
{
    static const char *const TEXT[STATION_SKY_COUNT] = {
        "Clear", "Partly cloudy", "Cloudy", "Fog", "Drizzle", "Rain", "Thunderstorm",
    };
    return (unsigned)sky < STATION_SKY_COUNT ? TEXT[sky] : "";
}

// Icons are designed on a 48 x 48 grid and scaled to the requested size.
typedef struct {
    hichi_gfx_t *g;
    double ox, oy, scale;
} pen_t;

static int round_int(double v)  // no libm needed
{
    return v >= 0 ? (int)(v + 0.5) : -(int)(-v + 0.5);
}

static int px(const pen_t *p, double u)
{
    return round_int(p->ox + u * p->scale);
}

static int py(const pen_t *p, double u)
{
    return round_int(p->oy + u * p->scale);
}

static int len(const pen_t *p, double u)  // a length, at least one pixel
{
    const int v = round_int(u * p->scale);
    return v < 1 ? 1 : v;
}

static void line(const pen_t *p, double x0, double y0, double x1, double y1, double width,
                 hichi_color_t c)
{
    hichi_gfx_thick_line(p->g, px(p, x0), py(p, y0), px(p, x1), py(p, y1), len(p, width), c);
}

static void sun(const pen_t *p, double cx, double cy, double r, double ray_in, double ray_out)
{
    static const double DIR[8][2] = {
        {1, 0}, {0.7071, 0.7071}, {0, 1}, {-0.7071, 0.7071},
        {-1, 0}, {-0.7071, -0.7071}, {0, -1}, {0.7071, -0.7071},
    };
    for (int i = 0; i < 8; ++i) {
        line(p, cx + DIR[i][0] * ray_in, cy + DIR[i][1] * ray_in, cx + DIR[i][0] * ray_out,
             cy + DIR[i][1] * ray_out, 3, HICHI_BLACK);
    }
    hichi_gfx_fill_circle(p->g, px(p, cx), py(p, cy), len(p, r) + len(p, 2), HICHI_BLACK);
    hichi_gfx_fill_circle(p->g, px(p, cx), py(p, cy), len(p, r), HICHI_YELLOW);
}

// Cloud of three puffs on a rounded base, offset by (dx, dy) and scaled by k
// on the 48-unit grid. Black pass grown by the outline width, then white.
static void cloud(const pen_t *p, double dx, double dy, double k)
{
    static const double PUFFS[3][3] = {{16, 26, 8}, {27, 21, 10}, {36, 27, 7}};
    for (int pass = 0; pass < 2; ++pass) {
        const int grow = pass == 0 ? len(p, 2) : 0;
        const hichi_color_t c = pass == 0 ? HICHI_BLACK : HICHI_WHITE;
        for (int i = 0; i < 3; ++i) {
            hichi_gfx_fill_circle(p->g, px(p, dx + k * PUFFS[i][0]), py(p, dy + k * PUFFS[i][1]),
                                  len(p, k * PUFFS[i][2]) + grow, c);
        }
        const int x0 = px(p, dx + k * 8) - grow, x1 = px(p, dx + k * 40) + grow;
        const int y0 = py(p, dy + k * 26) - grow, y1 = py(p, dy + k * 38) + grow;
        hichi_gfx_fill_round_rect(p->g, x0, y0, x1 - x0, y1 - y0, len(p, k * 6) + grow, c);
    }
}

void station_icon_draw(hichi_gfx_t *g, station_sky_t sky, int x, int y, int size)
{
    const pen_t p = {g, x, y, size / 48.0};
    switch (sky) {
    case STATION_SKY_CLEAR:
        sun(&p, 24, 24, 9, 13, 19);
        break;
    case STATION_SKY_PARTLY_CLOUDY:
        sun(&p, 16, 16, 7, 10, 14);
        cloud(&p, 9, 8, 0.8);
        break;
    case STATION_SKY_CLOUDY:
        cloud(&p, 0, 0, 1);
        break;
    case STATION_SKY_FOG:
        cloud(&p, 0, -6, 1);
        hichi_gfx_fill_rect(g, px(&p, 8), py(&p, 37), px(&p, 34) - px(&p, 8), len(&p, 2), HICHI_BLACK);
        hichi_gfx_fill_rect(g, px(&p, 14), py(&p, 41), px(&p, 40) - px(&p, 14), len(&p, 2), HICHI_BLACK);
        hichi_gfx_fill_rect(g, px(&p, 8), py(&p, 45), px(&p, 34) - px(&p, 8), len(&p, 2), HICHI_BLACK);
        break;
    case STATION_SKY_DRIZZLE: {
        static const double DOTS[5][2] = {{16, 39}, {26, 39}, {36, 39}, {21, 44}, {31, 44}};
        cloud(&p, 0, -6, 1);
        for (int i = 0; i < 5; ++i) {
            hichi_gfx_fill_circle(g, px(&p, DOTS[i][0]), py(&p, DOTS[i][1]), len(&p, 1.6), HICHI_BLACK);
        }
        break;
    }
    case STATION_SKY_RAIN:
        cloud(&p, 0, -6, 1);
        for (int i = 0; i < 3; ++i) {
            line(&p, 17 + 9 * i, 37, 14 + 9 * i, 45, 3, HICHI_BLACK);
        }
        break;
    case STATION_SKY_THUNDER:
        cloud(&p, 0, -6, 1);
        line(&p, 27, 35, 21, 41, 3, HICHI_RED);
        line(&p, 21, 41, 28, 41, 3, HICHI_RED);
        line(&p, 28, 41, 23, 46, 3, HICHI_RED);
        break;
    default:
        break;
    }
}

void station_battery_draw(hichi_gfx_t *g, int x, int y, const station_power_t *power,
                          hichi_color_t color)
{
    hichi_gfx_rect(g, x, y, 16, 9, color);
    hichi_gfx_fill_rect(g, x + 16, y + 3, 2, 3, color);
    if (power->external) {
        hichi_gfx_line(g, x + 9, y + 1, x + 6, y + 4, color);
        hichi_gfx_line(g, x + 6, y + 4, x + 10, y + 4, color);
        hichi_gfx_line(g, x + 10, y + 4, x + 7, y + 7, color);
        return;
    }
    const int percent = power->percent > 100 ? 100 : power->percent;
    const int fill = (12 * percent + 50) / 100;
    if (fill > 0) {
        hichi_gfx_fill_rect(g, x + 2, y + 2, fill, 5, color);
    }
}
