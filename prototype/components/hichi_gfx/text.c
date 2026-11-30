#include <stddef.h>
#include <string.h>

#include "hichi_gfx.h"

enum { REPLACEMENT = 0xfffd };

// Decodes one UTF-8 sequence. Invalid, overlong, surrogate or out-of-range
// input yields U+FFFD and consumes one byte.
static uint32_t decode(const char **text)
{
    const unsigned char *s = (const unsigned char *)*text;
    const unsigned char lead = s[0];
    uint32_t cp;
    int extra;
    if (lead < 0x80) {
        *text += 1;
        return lead;
    } else if (lead >= 0xc2 && lead <= 0xdf) {
        cp = lead & 0x1fu;
        extra = 1;
    } else if (lead >= 0xe0 && lead <= 0xef) {
        cp = lead & 0x0fu;
        extra = 2;
    } else if (lead >= 0xf0 && lead <= 0xf4) {
        cp = lead & 0x07u;
        extra = 3;
    } else {
        *text += 1;
        return REPLACEMENT;
    }
    for (int i = 1; i <= extra; ++i) {
        if ((s[i] & 0xc0) != 0x80) {
            *text += 1;
            return REPLACEMENT;
        }
        cp = (cp << 6) | (s[i] & 0x3fu);
    }
    static const uint32_t minimum[] = {0, 0x80, 0x800, 0x10000};
    if (cp < minimum[extra] || cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff)) {
        *text += 1;
        return REPLACEMENT;
    }
    *text += 1 + extra;
    return cp;
}

static bool is_combining(uint32_t cp)
{
    return cp >= 0x300 && cp <= 0x36f;
}

const hichi_glyph_t *hichi_font_glyph(const hichi_font_t *font, uint32_t codepoint)
{
    size_t lo = 0, hi = font->glyph_count;
    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;
        const uint32_t at = font->glyphs[mid].codepoint;
        if (at == codepoint) {
            return &font->glyphs[mid];
        }
        if (at < codepoint) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return NULL;
}

static uint32_t compose(const hichi_font_t *font, uint32_t base, uint32_t mark)
{
    size_t lo = 0, hi = font->compose_count;
    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;
        const hichi_font_compose_t *c = &font->compose[mid];
        if (c->base == base && c->mark == mark) {
            return c->composed;
        }
        if (c->base < base || (c->base == base && c->mark < mark)) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return 0;
}

// Next renderable character: decodes a codepoint, then folds following
// combining marks into it where the font has a composition. Marks that
// cannot be composed are dropped. Returns 0 at the end of the string.
static uint32_t next_char(const hichi_font_t *font, const char **text)
{
    while (**text != '\0') {
        uint32_t cp = decode(text);
        if (is_combining(cp)) {
            continue;  // stray mark with no base
        }
        while (**text != '\0') {
            const char *peek = *text;
            const uint32_t mark = decode(&peek);
            if (!is_combining(mark)) {
                break;
            }
            *text = peek;
            const uint32_t composed = compose(font, cp, mark);
            if (composed != 0) {
                cp = composed;
            }
        }
        return cp;
    }
    return 0;
}

static const hichi_glyph_t *glyph_or_fallback(const hichi_font_t *font, uint32_t cp)
{
    const hichi_glyph_t *glyph = hichi_font_glyph(font, cp);
    return glyph != NULL ? glyph : hichi_font_glyph(font, font->fallback);
}

// Width of one line starting at text; advances text past the line break.
static int line_width(const hichi_font_t *font, const char **text)
{
    int width = 0;
    for (;;) {
        const uint32_t cp = next_char(font, text);
        if (cp == 0 || cp == '\n') {
            return width;
        }
        const hichi_glyph_t *glyph = glyph_or_fallback(font, cp);
        if (glyph != NULL) {
            width += glyph->advance;
        }
    }
}

int hichi_font_text_width(const hichi_font_t *font, const char *utf8)
{
    int widest = 0;
    while (utf8 != NULL && *utf8 != '\0') {
        const int width = line_width(font, &utf8);
        if (width > widest) {
            widest = width;
        }
    }
    return widest;
}

static int draw_line(hichi_gfx_t *gfx, int x, int y, const hichi_font_t *font, const char **text,
                     hichi_color_t color)
{
    for (;;) {
        const uint32_t cp = next_char(font, text);
        if (cp == 0 || cp == '\n') {
            return x;
        }
        const hichi_glyph_t *glyph = glyph_or_fallback(font, cp);
        if (glyph == NULL) {
            continue;
        }
        if (glyph->width != 0) {
            hichi_gfx_bitmap1(gfx, x + glyph->left, y + glyph->top, font->bitmap + glyph->offset,
                              glyph->width, glyph->height, (size_t)(glyph->width + 7) / 8, color,
                              HICHI_TRANSPARENT);
        }
        x += glyph->advance;
    }
}

int hichi_gfx_text(hichi_gfx_t *gfx, int x, int y, const hichi_font_t *font, const char *utf8,
                   hichi_color_t color)
{
    int pen = x;
    while (utf8 != NULL && *utf8 != '\0') {
        const char *start = utf8;
        pen = draw_line(gfx, x, y, font, &utf8, color);
        if (utf8 > start && utf8[-1] == '\n') {
            y += font->line_height;
            pen = x;
        }
    }
    return pen;
}

void hichi_gfx_text_aligned(hichi_gfx_t *gfx, int x, int y, const hichi_font_t *font,
                            const char *utf8, hichi_color_t color, hichi_align_t align)
{
    while (utf8 != NULL && *utf8 != '\0') {
        const char *measure = utf8;
        const int width = line_width(font, &measure);
        const int start = align == HICHI_ALIGN_CENTER ? x - width / 2
                        : align == HICHI_ALIGN_RIGHT ? x - width
                        : x;
        draw_line(gfx, start, y, font, &utf8, color);
        y += font->line_height;
    }
}
