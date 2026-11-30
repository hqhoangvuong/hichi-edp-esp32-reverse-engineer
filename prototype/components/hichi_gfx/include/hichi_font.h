#pragma once

// Bitmap font format produced by tools/gen_fonts.py.

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint32_t codepoint;
    uint32_t offset;   // into hichi_font_t.bitmap
    uint8_t width;     // ink box; 0 for blank glyphs such as space
    uint8_t height;
    uint8_t advance;   // pen advance in pixels
    int8_t left;       // pen x to ink box left
    int8_t top;        // baseline to ink box top (negative = above baseline)
} hichi_glyph_t;

// Canonical composition: base + combining mark -> precomposed glyph.
typedef struct {
    uint32_t base;
    uint32_t mark;
    uint32_t composed;
} hichi_font_compose_t;

typedef struct {
    const char *name;
    uint8_t size_px;
    uint8_t line_height;
    uint8_t ascent;   // pixels above baseline
    uint8_t descent;  // pixels below baseline
    const uint8_t *bitmap;  // rows MSB first, each row padded to a byte
    const hichi_glyph_t *glyphs;  // sorted by codepoint
    uint16_t glyph_count;
    const hichi_font_compose_t *compose;  // sorted by (base, mark)
    uint16_t compose_count;
    uint32_t fallback;  // drawn for missing glyphs
} hichi_font_t;

// Returns the glyph for codepoint, or NULL.
const hichi_glyph_t *hichi_font_glyph(const hichi_font_t *font, uint32_t codepoint);

#ifdef __cplusplus
}
#endif
