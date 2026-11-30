#include "hichi_gfx.h"

#include <stdlib.h>
#include <string.h>

// Coordinates beyond this are clipped before rasterizing so pathological
// arguments cannot cause long loops.
enum { COORD_LIMIT = 16384 };

static int max_int(int a, int b) { return a > b ? a : b; }
static int min_int(int a, int b) { return a < b ? a : b; }

static inline void put(uint8_t *frame, int x, int y, uint8_t color)
{
    uint8_t *byte = frame + y * HICHI_GFX_ROW_BYTES + (x >> 2);
    const int shift = 6 - ((x & 3) << 1);
    *byte = (uint8_t)((*byte & ~(3u << shift)) | ((unsigned)color << shift));
}

static inline bool in_clip(const hichi_gfx_t *gfx, int x, int y)
{
    return x >= gfx->clip_x0 && x < gfx->clip_x1 && y >= gfx->clip_y0 && y < gfx->clip_y1;
}

static inline bool drawable(hichi_color_t color)
{
    return color <= HICHI_RED;
}

void hichi_gfx_init(hichi_gfx_t *gfx, uint8_t frame[HICHI_GFX_FRAME_BYTES])
{
    gfx->frame = frame;
    hichi_gfx_reset_clip(gfx);
}

void hichi_gfx_reset_clip(hichi_gfx_t *gfx)
{
    gfx->clip_x0 = 0;
    gfx->clip_y0 = 0;
    gfx->clip_x1 = HICHI_GFX_WIDTH;
    gfx->clip_y1 = HICHI_GFX_HEIGHT;
}

void hichi_gfx_set_clip(hichi_gfx_t *gfx, int x, int y, int width, int height)
{
    const long long x1 = (long long)x + (width > 0 ? width : 0);
    const long long y1 = (long long)y + (height > 0 ? height : 0);
    gfx->clip_x0 = max_int(x, 0);
    gfx->clip_y0 = max_int(y, 0);
    gfx->clip_x1 = (int)(x1 < HICHI_GFX_WIDTH ? x1 : HICHI_GFX_WIDTH);
    gfx->clip_y1 = (int)(y1 < HICHI_GFX_HEIGHT ? y1 : HICHI_GFX_HEIGHT);
    if (gfx->clip_x1 < gfx->clip_x0) {
        gfx->clip_x1 = gfx->clip_x0;
    }
    if (gfx->clip_y1 < gfx->clip_y0) {
        gfx->clip_y1 = gfx->clip_y0;
    }
}

void hichi_gfx_pixel(hichi_gfx_t *gfx, int x, int y, hichi_color_t color)
{
    if (drawable(color) && in_clip(gfx, x, y)) {
        put(gfx->frame, x, y, (uint8_t)color);
    }
}

hichi_color_t hichi_gfx_get_pixel(const hichi_gfx_t *gfx, int x, int y)
{
    if (x < 0 || y < 0 || x >= HICHI_GFX_WIDTH || y >= HICHI_GFX_HEIGHT) {
        return HICHI_TRANSPARENT;
    }
    const uint8_t byte = gfx->frame[y * HICHI_GFX_ROW_BYTES + (x >> 2)];
    return (hichi_color_t)((byte >> (6 - ((x & 3) << 1))) & 3);
}

// Clipped span [x0, x1) on row y, already validated against the clip.
static void span(uint8_t *frame, int x0, int x1, int y, uint8_t color)
{
    while (x0 < x1 && (x0 & 3) != 0) {
        put(frame, x0++, y, color);
    }
    const int whole = (x1 - x0) >> 2;
    if (whole > 0) {
        memset(frame + y * HICHI_GFX_ROW_BYTES + (x0 >> 2), color * 0x55, (size_t)whole);
        x0 += whole << 2;
    }
    while (x0 < x1) {
        put(frame, x0++, y, color);
    }
}

void hichi_gfx_hline(hichi_gfx_t *gfx, int x, int y, int width, hichi_color_t color)
{
    if (!drawable(color) || width <= 0 || y < gfx->clip_y0 || y >= gfx->clip_y1) {
        return;
    }
    const long long end = (long long)x + width;
    const int x0 = max_int(x, gfx->clip_x0);
    const int x1 = (int)(end < gfx->clip_x1 ? end : gfx->clip_x1);
    if (x0 < x1) {
        span(gfx->frame, x0, x1, y, (uint8_t)color);
    }
}

void hichi_gfx_vline(hichi_gfx_t *gfx, int x, int y, int height, hichi_color_t color)
{
    if (!drawable(color) || height <= 0 || x < gfx->clip_x0 || x >= gfx->clip_x1) {
        return;
    }
    const long long end = (long long)y + height;
    const int y0 = max_int(y, gfx->clip_y0);
    const int y1 = (int)(end < gfx->clip_y1 ? end : gfx->clip_y1);
    for (int row = y0; row < y1; ++row) {
        put(gfx->frame, x, row, (uint8_t)color);
    }
}

void hichi_gfx_fill_rect(hichi_gfx_t *gfx, int x, int y, int width, int height,
                         hichi_color_t color)
{
    if (height <= 0) {
        return;
    }
    const long long end = (long long)y + height;
    const int y0 = max_int(y, gfx->clip_y0);
    const int y1 = (int)(end < gfx->clip_y1 ? end : gfx->clip_y1);
    for (int row = y0; row < y1; ++row) {
        hichi_gfx_hline(gfx, x, row, width, color);
    }
}

void hichi_gfx_clear(hichi_gfx_t *gfx, hichi_color_t color)
{
    hichi_gfx_fill_rect(gfx, gfx->clip_x0, gfx->clip_y0, gfx->clip_x1 - gfx->clip_x0,
                        gfx->clip_y1 - gfx->clip_y0, color);
}

void hichi_gfx_rect(hichi_gfx_t *gfx, int x, int y, int width, int height, hichi_color_t color)
{
    if (width <= 0 || height <= 0) {
        return;
    }
    hichi_gfx_hline(gfx, x, y, width, color);
    if (height > 1) {
        hichi_gfx_hline(gfx, x, (int)((long long)y + height - 1), width, color);
    }
    if (height > 2) {
        hichi_gfx_vline(gfx, x, y + 1, height - 2, color);
        if (width > 1) {
            hichi_gfx_vline(gfx, (int)((long long)x + width - 1), y + 1, height - 2, color);
        }
    }
}

// Cohen-Sutherland against [-COORD_LIMIT, COORD_LIMIT]^2. Returns false when
// the line misses that box entirely.
static int outcode(long long x, long long y)
{
    return (x < -COORD_LIMIT) | ((x > COORD_LIMIT) << 1) | ((y < -COORD_LIMIT) << 2) |
           ((y > COORD_LIMIT) << 3);
}

static bool limit_line(long long *x0, long long *y0, long long *x1, long long *y1)
{
    int c0 = outcode(*x0, *y0);
    int c1 = outcode(*x1, *y1);
    while (c0 | c1) {
        if (c0 & c1) {
            return false;
        }
        const int c = c0 ? c0 : c1;
        long long x, y;
        const long long dx = *x1 - *x0, dy = *y1 - *y0;
        if (c & 8) {
            y = COORD_LIMIT;
            x = *x0 + dx * (y - *y0) / dy;
        } else if (c & 4) {
            y = -COORD_LIMIT;
            x = *x0 + dx * (y - *y0) / dy;
        } else if (c & 2) {
            x = COORD_LIMIT;
            y = *y0 + dy * (x - *x0) / dx;
        } else {
            x = -COORD_LIMIT;
            y = *y0 + dy * (x - *x0) / dx;
        }
        if (c == c0) {
            *x0 = x;
            *y0 = y;
            c0 = outcode(x, y);
        } else {
            *x1 = x;
            *y1 = y;
            c1 = outcode(x, y);
        }
    }
    return true;
}

typedef void (*plot_fn)(hichi_gfx_t *gfx, int x, int y, int size, hichi_color_t color);

static void plot_pixel(hichi_gfx_t *gfx, int x, int y, int size, hichi_color_t color)
{
    (void)size;
    hichi_gfx_pixel(gfx, x, y, color);
}

static void plot_square(hichi_gfx_t *gfx, int x, int y, int size, hichi_color_t color)
{
    hichi_gfx_fill_rect(gfx, x - size / 2, y - size / 2, size, size, color);
}

static void bresenham(hichi_gfx_t *gfx, int ax, int ay, int bx, int by, int size,
                      hichi_color_t color, plot_fn plot)
{
    long long x0 = ax, y0 = ay, x1 = bx, y1 = by;
    if (!drawable(color) || !limit_line(&x0, &y0, &x1, &y1)) {
        return;
    }
    int x = (int)x0, y = (int)y0;
    const int ex = (int)x1, ey = (int)y1;
    const int dx = abs(ex - x), sx = x < ex ? 1 : -1;
    const int dy = -abs(ey - y), sy = y < ey ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        plot(gfx, x, y, size, color);
        if (x == ex && y == ey) {
            break;
        }
        const int e2 = 2 * err;
        if (e2 >= dy) {
            err += dy;
            x += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y += sy;
        }
    }
}

void hichi_gfx_line(hichi_gfx_t *gfx, int x0, int y0, int x1, int y1, hichi_color_t color)
{
    bresenham(gfx, x0, y0, x1, y1, 1, color, plot_pixel);
}

void hichi_gfx_thick_line(hichi_gfx_t *gfx, int x0, int y0, int x1, int y1, int thickness,
                          hichi_color_t color)
{
    if (thickness <= 1) {
        hichi_gfx_line(gfx, x0, y0, x1, y1, color);
        return;
    }
    bresenham(gfx, x0, y0, x1, y1, min_int(thickness, 64), color, plot_square);
}

void hichi_gfx_circle(hichi_gfx_t *gfx, int cx, int cy, int radius, hichi_color_t color)
{
    if (radius < 0 || radius > COORD_LIMIT) {
        return;
    }
    int x = radius, y = 0, err = 1 - radius;
    while (x >= y) {
        hichi_gfx_pixel(gfx, cx + x, cy + y, color);
        hichi_gfx_pixel(gfx, cx + y, cy + x, color);
        hichi_gfx_pixel(gfx, cx - y, cy + x, color);
        hichi_gfx_pixel(gfx, cx - x, cy + y, color);
        hichi_gfx_pixel(gfx, cx - x, cy - y, color);
        hichi_gfx_pixel(gfx, cx - y, cy - x, color);
        hichi_gfx_pixel(gfx, cx + y, cy - x, color);
        hichi_gfx_pixel(gfx, cx + x, cy - y, color);
        ++y;
        if (err < 0) {
            err += 2 * y + 1;
        } else {
            --x;
            err += 2 * (y - x) + 1;
        }
    }
}

// Filled quarter-circle spans: for each dy in [0, radius], half-width dx such
// that the pixel centres are inside the circle (dx^2 + dy^2 <= r^2 + r).
static int half_width(int radius, int dy)
{
    const unsigned long long target =
        (unsigned long long)radius * radius + radius - (unsigned long long)dy * dy;
    // Integer square root (floor) by bitwise method.
    unsigned long long root = 0, bit = 1ULL << 62;
    unsigned long long rest = target;
    while (bit > rest) {
        bit >>= 2;
    }
    while (bit != 0) {
        if (rest >= root + bit) {
            rest -= root + bit;
            root = (root >> 1) + bit;
        } else {
            root >>= 1;
        }
        bit >>= 2;
    }
    return (int)root;
}

void hichi_gfx_fill_circle(hichi_gfx_t *gfx, int cx, int cy, int radius, hichi_color_t color)
{
    if (radius < 0 || radius > COORD_LIMIT) {
        return;
    }
    for (int dy = 0; dy <= radius; ++dy) {
        const int dx = half_width(radius, dy);
        hichi_gfx_hline(gfx, cx - dx, cy + dy, 2 * dx + 1, color);
        if (dy != 0) {
            hichi_gfx_hline(gfx, cx - dx, cy - dy, 2 * dx + 1, color);
        }
    }
}

void hichi_gfx_fill_round_rect(hichi_gfx_t *gfx, int x, int y, int width, int height, int radius,
                               hichi_color_t color)
{
    if (width <= 0 || height <= 0) {
        return;
    }
    radius = max_int(0, min_int(radius, min_int(width, height) / 2));
    if (radius == 0) {
        hichi_gfx_fill_rect(gfx, x, y, width, height, color);
        return;
    }
    hichi_gfx_fill_rect(gfx, x, y + radius, width, height - 2 * radius, color);
    for (int dy = 1; dy <= radius; ++dy) {
        // Row dy pixels away from the corner centres' row.
        const int inset = radius - half_width(radius, dy);
        hichi_gfx_hline(gfx, x + inset, y + radius - dy, width - 2 * inset, color);
        hichi_gfx_hline(gfx, x + inset, y + height - 1 - radius + dy, width - 2 * inset, color);
    }
}

// Clamps a clip edge, relative to the image origin, to [0, size].
static int clip_start(long long edge, int size)
{
    return edge < 0 ? 0 : edge > size ? size : (int)edge;
}

void hichi_gfx_bitmap1(hichi_gfx_t *gfx, int x, int y, const uint8_t *bits, int width, int height,
                       size_t stride, hichi_color_t fg, hichi_color_t bg)
{
    if (bits == NULL || width <= 0 || height <= 0) {
        return;
    }
    const int row0 = clip_start((long long)gfx->clip_y0 - y, height);
    const int row1 = clip_start((long long)gfx->clip_y1 - y, height);
    const int col0 = clip_start((long long)gfx->clip_x0 - x, width);
    const int col1 = clip_start((long long)gfx->clip_x1 - x, width);
    for (int row = row0; row < row1; ++row) {
        const uint8_t *line = bits + (size_t)row * stride;
        for (int col = col0; col < col1; ++col) {
            const bool set = (line[col >> 3] >> (7 - (col & 7))) & 1;
            const hichi_color_t color = set ? fg : bg;
            if (drawable(color)) {
                put(gfx->frame, x + col, y + row, (uint8_t)color);
            }
        }
    }
}

void hichi_gfx_blit2(hichi_gfx_t *gfx, int x, int y, const uint8_t *src, int width, int height,
                     size_t stride, hichi_color_t transparent)
{
    if (src == NULL || width <= 0 || height <= 0) {
        return;
    }
    for (int row = 0; row < height; ++row) {
        const long long py = (long long)y + row;
        if (py < gfx->clip_y0 || py >= gfx->clip_y1) {
            continue;
        }
        const uint8_t *line = src + (size_t)row * stride;
        for (int col = 0; col < width; ++col) {
            const long long px = (long long)x + col;
            if (px < gfx->clip_x0 || px >= gfx->clip_x1) {
                continue;
            }
            const uint8_t color = (line[col >> 2] >> (6 - ((col & 3) << 1))) & 3;
            if (color != transparent) {
                put(gfx->frame, (int)px, (int)py, color);
            }
        }
    }
}
