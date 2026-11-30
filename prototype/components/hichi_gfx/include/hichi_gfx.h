#pragma once

// Drawing on the packed 400 x 300 four-colour framebuffer used by the Hichi
// panel driver. Plain C, no ESP-IDF dependency; the same code renders on a
// host for tools/epd-preview.html.
//
// Frame format (identical to the stock upload format and the panel stream):
// row-major, 100 bytes per row, four 2-bit pixels per byte, leftmost pixel in
// bits 7:6. Indices: black 0, white 1, yellow 2, red 3.
//
// All drawing is clipped to the current clip rectangle (initially the screen).

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "hichi_font.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    HICHI_GFX_WIDTH = 400,
    HICHI_GFX_HEIGHT = 300,
    HICHI_GFX_ROW_BYTES = HICHI_GFX_WIDTH / 4,
    HICHI_GFX_FRAME_BYTES = HICHI_GFX_ROW_BYTES * HICHI_GFX_HEIGHT,
};

typedef enum {
    HICHI_BLACK = 0,
    HICHI_WHITE = 1,
    HICHI_YELLOW = 2,
    HICHI_RED = 3,
    // Only valid as a background colour: leave those pixels unchanged.
    HICHI_TRANSPARENT = 0xff,
} hichi_color_t;

typedef enum {
    HICHI_ALIGN_LEFT,
    HICHI_ALIGN_CENTER,
    HICHI_ALIGN_RIGHT,
} hichi_align_t;

typedef struct {
    uint8_t *frame;  // HICHI_GFX_FRAME_BYTES
    int clip_x0, clip_y0, clip_x1, clip_y1;  // half-open
} hichi_gfx_t;

void hichi_gfx_init(hichi_gfx_t *gfx, uint8_t frame[HICHI_GFX_FRAME_BYTES]);

// Restrict drawing to a rectangle (intersected with the screen).
void hichi_gfx_set_clip(hichi_gfx_t *gfx, int x, int y, int width, int height);
void hichi_gfx_reset_clip(hichi_gfx_t *gfx);

// Fills the whole clip rectangle.
void hichi_gfx_clear(hichi_gfx_t *gfx, hichi_color_t color);

void hichi_gfx_pixel(hichi_gfx_t *gfx, int x, int y, hichi_color_t color);
// Returns the colour at (x, y), or HICHI_TRANSPARENT outside the screen.
hichi_color_t hichi_gfx_get_pixel(const hichi_gfx_t *gfx, int x, int y);

void hichi_gfx_hline(hichi_gfx_t *gfx, int x, int y, int width, hichi_color_t color);
void hichi_gfx_vline(hichi_gfx_t *gfx, int x, int y, int height, hichi_color_t color);
void hichi_gfx_line(hichi_gfx_t *gfx, int x0, int y0, int x1, int y1, hichi_color_t color);
// Line of the given thickness (square pen centred on the line).
void hichi_gfx_thick_line(hichi_gfx_t *gfx, int x0, int y0, int x1, int y1, int thickness,
                          hichi_color_t color);
void hichi_gfx_rect(hichi_gfx_t *gfx, int x, int y, int width, int height, hichi_color_t color);
void hichi_gfx_fill_rect(hichi_gfx_t *gfx, int x, int y, int width, int height,
                         hichi_color_t color);
void hichi_gfx_circle(hichi_gfx_t *gfx, int cx, int cy, int radius, hichi_color_t color);
void hichi_gfx_fill_circle(hichi_gfx_t *gfx, int cx, int cy, int radius, hichi_color_t color);
void hichi_gfx_fill_round_rect(hichi_gfx_t *gfx, int x, int y, int width, int height, int radius,
                               hichi_color_t color);

// 1-bit bitmap, rows MSB first, stride in bytes. Set bits use fg, clear bits
// use bg (HICHI_TRANSPARENT to skip).
void hichi_gfx_bitmap1(hichi_gfx_t *gfx, int x, int y, const uint8_t *bits, int width, int height,
                       size_t stride, hichi_color_t fg, hichi_color_t bg);

// Packed 2-bit image in frame format (e.g. exported from epd-preview.html).
// Pixels equal to transparent are skipped (HICHI_TRANSPARENT copies all).
void hichi_gfx_blit2(hichi_gfx_t *gfx, int x, int y, const uint8_t *src, int width, int height,
                     size_t stride, hichi_color_t transparent);

// ---- text (UTF-8) ----
//
// y is the baseline. '\n' starts a new line font->line_height below.
// Combining marks (U+0300..U+036F) are composed with the preceding letter
// when the font has the precomposed glyph, so NFC and NFD Vietnamese render
// identically. Unknown characters draw the font's fallback glyph.

// Returns the pen x position after the last line.
int hichi_gfx_text(hichi_gfx_t *gfx, int x, int y, const hichi_font_t *font, const char *utf8,
                   hichi_color_t color);
// Each line is aligned relative to x.
void hichi_gfx_text_aligned(hichi_gfx_t *gfx, int x, int y, const hichi_font_t *font,
                            const char *utf8, hichi_color_t color, hichi_align_t align);
// Width in pixels of the widest line (sum of advances).
int hichi_font_text_width(const hichi_font_t *font, const char *utf8);

#ifdef __cplusplus
}
#endif
