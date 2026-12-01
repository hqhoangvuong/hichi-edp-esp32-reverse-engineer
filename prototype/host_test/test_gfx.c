// Host tests for hichi_gfx: packing, primitives against a naive reference,
// clipping, and UTF-8 / Vietnamese text.

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "demo_screen.h"
#include "hichi_fonts.h"
#include "hichi_gfx.h"

int check_failures;

static uint8_t frame[HICHI_GFX_FRAME_BYTES];
static uint8_t other[HICHI_GFX_FRAME_BYTES];
static uint8_t model[HICHI_GFX_HEIGHT][HICHI_GFX_WIDTH];

static unsigned rng_state = 12345;
static int rnd(int lo, int hi)  // inclusive
{
    rng_state = rng_state * 1103515245u + 12345u;
    return lo + (int)((rng_state >> 8) % (unsigned)(hi - lo + 1));
}

static void test_packing(void)
{
    hichi_gfx_t g;
    hichi_gfx_init(&g, frame);
    memset(frame, 0xee, sizeof(frame));
    for (int x = 0; x < 4; ++x) {
        hichi_gfx_pixel(&g, x, 0, (hichi_color_t)x);
    }
    // Stock upload test vector: indices [0,1,2,3] pack to 0x1b.
    CHECK_EQ_INT(frame[0], 0x1b);
    hichi_gfx_pixel(&g, 399, 299, HICHI_BLACK);
    CHECK_EQ_INT(frame[HICHI_GFX_FRAME_BYTES - 1], 0xec);
    const uint8_t expected[4] = {0x00, 0x55, 0xaa, 0xff};
    for (int c = 0; c < 4; ++c) {
        hichi_gfx_clear(&g, (hichi_color_t)c);
        int uniform = 1;
        for (size_t i = 0; i < sizeof(frame); ++i) {
            uniform &= frame[i] == expected[c];
        }
        CHECK(uniform);
    }
    CHECK(hichi_gfx_get_pixel(&g, -1, 0) == HICHI_TRANSPARENT);
    CHECK(hichi_gfx_get_pixel(&g, 400, 0) == HICHI_TRANSPARENT);
    hichi_gfx_pixel(&g, 5, 5, HICHI_TRANSPARENT);
    CHECK(hichi_gfx_get_pixel(&g, 5, 5) == HICHI_RED);
}

static void model_from_frame(const hichi_gfx_t *g)
{
    for (int y = 0; y < HICHI_GFX_HEIGHT; ++y) {
        for (int x = 0; x < HICHI_GFX_WIDTH; ++x) {
            model[y][x] = (uint8_t)hichi_gfx_get_pixel(g, x, y);
        }
    }
}

static int frame_matches_model(const hichi_gfx_t *g)
{
    for (int y = 0; y < HICHI_GFX_HEIGHT; ++y) {
        for (int x = 0; x < HICHI_GFX_WIDTH; ++x) {
            if ((uint8_t)hichi_gfx_get_pixel(g, x, y) != model[y][x]) {
                fprintf(stderr, "mismatch at %d,%d\n", x, y);
                return 0;
            }
        }
    }
    return 1;
}

static void model_rect(const hichi_gfx_t *g, long long x, long long y, long long w, long long h,
                       uint8_t c, int outline)
{
    for (long long py = y; py < y + h; ++py) {
        for (long long px = x; px < x + w; ++px) {
            if (outline && px != x && px != x + w - 1 && py != y && py != y + h - 1) {
                continue;
            }
            if (px >= g->clip_x0 && px < g->clip_x1 && py >= g->clip_y0 && py < g->clip_y1) {
                model[py][px] = c;
            }
        }
    }
}

static void test_rects_against_model(void)
{
    hichi_gfx_t g;
    hichi_gfx_init(&g, frame);
    hichi_gfx_clear(&g, HICHI_WHITE);
    model_from_frame(&g);
    for (int i = 0; i < 3000; ++i) {
        if (i % 50 == 0) {
            if (rnd(0, 2) == 0) {
                hichi_gfx_reset_clip(&g);
            } else {
                hichi_gfx_set_clip(&g, rnd(-50, 420), rnd(-50, 320), rnd(-10, 450), rnd(-10, 350));
            }
        }
        const int x = rnd(-30, 410), y = rnd(-30, 310), w = rnd(-3, 120), h = rnd(-3, 60);
        const uint8_t c = (uint8_t)rnd(0, 3);
        switch (rnd(0, 3)) {
        case 0:
            hichi_gfx_fill_rect(&g, x, y, w, h, (hichi_color_t)c);
            model_rect(&g, x, y, w, h, c, 0);
            break;
        case 1:
            hichi_gfx_rect(&g, x, y, w, h, (hichi_color_t)c);
            model_rect(&g, x, y, w, h, c, 1);
            break;
        case 2:
            hichi_gfx_hline(&g, x, y, w, (hichi_color_t)c);
            model_rect(&g, x, y, w, 1, c, 0);
            break;
        default:
            hichi_gfx_vline(&g, x, y, h, (hichi_color_t)c);
            model_rect(&g, x, y, 1, h, c, 0);
            break;
        }
    }
    CHECK(frame_matches_model(&g));
}

static void test_extreme_coordinates(void)
{
    hichi_gfx_t g;
    hichi_gfx_init(&g, frame);
    hichi_gfx_clear(&g, HICHI_WHITE);
    memcpy(other, frame, sizeof(frame));
    // All of these miss the screen and must neither hang nor write.
    hichi_gfx_line(&g, INT_MIN, INT_MIN, INT_MIN + 5, INT_MAX, HICHI_BLACK);
    hichi_gfx_fill_rect(&g, INT_MAX - 2, 0, INT_MAX, 10, HICHI_BLACK);
    hichi_gfx_hline(&g, INT_MIN, 400, INT_MAX, HICHI_BLACK);
    hichi_gfx_fill_circle(&g, INT_MIN / 2, 0, 10, HICHI_BLACK);
    hichi_gfx_bitmap1(&g, INT_MAX - 3, INT_MIN, frame, 16, 16, 2, HICHI_BLACK, HICHI_RED);
    CHECK(memcmp(frame, other, sizeof(frame)) == 0);
    // Crossing the screen from far away draws only the visible part.
    hichi_gfx_line(&g, -1000000000, 150, 1000000000, 150, HICHI_BLACK);
    hichi_gfx_hline(&g, -1000000000, 151, 2000000000, HICHI_RED);
    for (int x = 0; x < 400; ++x) {
        CHECK(hichi_gfx_get_pixel(&g, x, 150) == HICHI_BLACK);
        CHECK(hichi_gfx_get_pixel(&g, x, 151) == HICHI_RED);
    }
}

static void test_lines_and_circles(void)
{
    hichi_gfx_t g;
    hichi_gfx_init(&g, frame);
    hichi_gfx_clear(&g, HICHI_WHITE);
    hichi_gfx_line(&g, 10, 10, 50, 30, HICHI_BLACK);
    CHECK(hichi_gfx_get_pixel(&g, 10, 10) == HICHI_BLACK);
    CHECK(hichi_gfx_get_pixel(&g, 50, 30) == HICHI_BLACK);
    int count = 0;
    for (int y = 0; y < 40; ++y) {
        for (int x = 0; x < 60; ++x) {
            count += hichi_gfx_get_pixel(&g, x, y) == HICHI_BLACK;
        }
    }
    CHECK_EQ_INT(count, 41);  // one pixel per column for an x-major line

    hichi_gfx_clear(&g, HICHI_WHITE);
    hichi_gfx_fill_circle(&g, 100, 100, 0, HICHI_RED);
    CHECK(hichi_gfx_get_pixel(&g, 100, 100) == HICHI_RED);
    CHECK(hichi_gfx_get_pixel(&g, 101, 100) == HICHI_WHITE);
    hichi_gfx_fill_circle(&g, 200, 150, 20, HICHI_BLACK);
    for (int dy = -25; dy <= 25; ++dy) {
        for (int dx = -25; dx <= 25; ++dx) {
            const hichi_color_t c = hichi_gfx_get_pixel(&g, 200 + dx, 150 + dy);
            // Symmetric in both axes, and inside r^2 + r.
            CHECK(c == hichi_gfx_get_pixel(&g, 200 - dx, 150 + dy));
            CHECK(c == hichi_gfx_get_pixel(&g, 200 + dx, 150 - dy));
            CHECK((c == HICHI_BLACK) == (dx * dx + dy * dy <= 20 * 20 + 20));
        }
    }
    // Outline circle points lie on the filled circle's boundary ring.
    hichi_gfx_clear(&g, HICHI_WHITE);
    hichi_gfx_circle(&g, 200, 150, 20, HICHI_BLACK);
    CHECK(hichi_gfx_get_pixel(&g, 220, 150) == HICHI_BLACK);
    CHECK(hichi_gfx_get_pixel(&g, 200, 130) == HICHI_BLACK);
    CHECK(hichi_gfx_get_pixel(&g, 200, 150) == HICHI_WHITE);
}

static void test_bitmaps(void)
{
    hichi_gfx_t g;
    hichi_gfx_init(&g, frame);
    hichi_gfx_clear(&g, HICHI_YELLOW);
    const uint8_t bits[2] = {0xa0, 0x40};  // 3x2: X.X / .X.
    hichi_gfx_bitmap1(&g, 397, 298, bits, 3, 2, 1, HICHI_BLACK, HICHI_TRANSPARENT);
    CHECK(hichi_gfx_get_pixel(&g, 397, 298) == HICHI_BLACK);
    CHECK(hichi_gfx_get_pixel(&g, 398, 298) == HICHI_YELLOW);
    CHECK(hichi_gfx_get_pixel(&g, 399, 298) == HICHI_BLACK);
    CHECK(hichi_gfx_get_pixel(&g, 398, 299) == HICHI_BLACK);
    hichi_gfx_bitmap1(&g, 0, 0, bits, 3, 2, 1, HICHI_RED, HICHI_WHITE);
    CHECK(hichi_gfx_get_pixel(&g, 1, 0) == HICHI_WHITE);
    CHECK(hichi_gfx_get_pixel(&g, 1, 1) == HICHI_RED);

    // blit2 of the frame's own top-left 8x2 at an unaligned offset.
    const uint8_t src[4] = {0x1b, 0xe4, 0xff, 0x00};  // row0: 0123 3210, row1: 3333 0000
    hichi_gfx_clear(&g, HICHI_WHITE);
    hichi_gfx_blit2(&g, 3, 7, src, 8, 2, 2, HICHI_TRANSPARENT);
    const int row0[8] = {0, 1, 2, 3, 3, 2, 1, 0};
    for (int i = 0; i < 8; ++i) {
        CHECK(hichi_gfx_get_pixel(&g, 3 + i, 7) == (hichi_color_t)row0[i]);
        CHECK(hichi_gfx_get_pixel(&g, 3 + i, 8) == (i < 4 ? HICHI_RED : HICHI_BLACK));
    }
    hichi_gfx_clear(&g, HICHI_YELLOW);
    hichi_gfx_blit2(&g, 0, 0, src, 8, 1, 2, HICHI_WHITE);
    CHECK(hichi_gfx_get_pixel(&g, 1, 0) == HICHI_YELLOW);
    CHECK(hichi_gfx_get_pixel(&g, 2, 0) == HICHI_YELLOW + 0);
    CHECK(hichi_gfx_get_pixel(&g, 3, 0) == HICHI_RED);
}

static void render(const hichi_font_t *font, const char *text, uint8_t *out)
{
    hichi_gfx_t g;
    hichi_gfx_init(&g, out);
    hichi_gfx_clear(&g, HICHI_WHITE);
    hichi_gfx_text(&g, 5, 40, font, text, HICHI_BLACK);
}

static void test_text(void)
{
    const hichi_font_t *f = &hichi_font_sans_20;

    // NFC, NFD (canonical order) and NFD with marks in the other order.
    render(f, "Hà Nội, Thứ Bảy, nghệ", frame);
    render(f, "Ha\xcc\x80 No\xcc\x82\xcc\xa3i, Thu\xcc\x9b\xcc\x81 Ba\xcc\x89y, nghe\xcc\xa3\xcc\x82",
           other);
    CHECK(memcmp(frame, other, sizeof(frame)) == 0);
    render(f, "Ha\xcc\x80 No\xcc\xa3\xcc\x82i, Thu\xcc\x81\xcc\x9b Ba\xcc\x89y, nghe\xcc\x82\xcc\xa3",
           other);
    CHECK(memcmp(frame, other, sizeof(frame)) == 0);

    // Invalid UTF-8 and missing glyphs draw the fallback '?'.
    render(f, "?", frame);
    render(f, "\xff", other);
    CHECK(memcmp(frame, other, sizeof(frame)) == 0);
    render(f, "\xe2\x82\xac", other);  // U+20AC not in the charset
    CHECK(memcmp(frame, other, sizeof(frame)) == 0);
    render(f, "\xc0\xaf", other);  // overlong '/': two invalid bytes -> "??"
    render(f, "??", frame);
    CHECK(memcmp(frame, other, sizeof(frame)) == 0);
    render(f, "\xed\xa0\x80", other);  // surrogate: three replacement chars
    render(f, "???", frame);
    CHECK(memcmp(frame, other, sizeof(frame)) == 0);
    render(f, "ab\xe1\xba", other);  // truncated at end of string
    render(f, "ab??", frame);
    CHECK(memcmp(frame, other, sizeof(frame)) == 0);
    // A stray combining mark at the start or an uncomposable one is dropped.
    render(f, "\xcc\x81x\xcc\x8a", other);
    render(f, "x", frame);
    CHECK(memcmp(frame, other, sizeof(frame)) == 0);

    // Every Vietnamese letter has its own glyph in each "vi" font.
    static const char *const letters =
        "aàảãáạăằẳẵắặâầẩẫấậeèẻẽéẹêềểễếệiìỉĩíịoòỏõóọôồổỗốộơờởỡớợuùủũúụưừửữứựyỳỷỹýỵđ"
        "AÀẢÃÁẠĂẰẲẴẮẶÂẦẨẪẤẬEÈẺẼÉẸÊỀỂỄẾỆIÌỈĨÍỊOÒỎÕÓỌÔỒỔỖỐỘƠỜỞỠỚỢUÙỦŨÚỤƯỪỬỮỨỰYỲỶỸÝỴĐ";
    const hichi_font_t *vi_fonts[] = {&hichi_font_sans_14, &hichi_font_sans_20,
                                      &hichi_font_sans_bold_28};
    for (size_t i = 0; i < 3; ++i) {
        int glyphs = 0;
        for (const unsigned char *p = (const unsigned char *)letters; *p != 0;) {
            uint32_t cp;
            if (*p < 0x80) {
                cp = *p++;
            } else if (*p < 0xe0) {
                cp = (uint32_t)(p[0] & 0x1f) << 6 | (p[1] & 0x3f);
                p += 2;
            } else {
                cp = (uint32_t)(p[0] & 0x0f) << 12 | (uint32_t)(p[1] & 0x3f) << 6 | (p[2] & 0x3f);
                p += 3;
            }
            const hichi_glyph_t *glyph = hichi_font_glyph(vi_fonts[i], cp);
            CHECK(glyph != NULL && glyph->width > 0);
            ++glyphs;
        }
        CHECK_EQ_INT(glyphs, 2 * (12 * 6 + 1));
    }

    // Width is the sum of advances; widest line wins.
    const hichi_glyph_t *a = hichi_font_glyph(f, 'A');
    const hichi_glyph_t *v = hichi_font_glyph(f, 'V');
    CHECK(a != NULL && v != NULL);
    CHECK_EQ_INT(hichi_font_text_width(f, "AV"), a->advance + v->advance);
    CHECK_EQ_INT(hichi_font_text_width(f, "A\nAV\nV"), a->advance + v->advance);
    CHECK_EQ_INT(hichi_font_text_width(f, ""), 0);

    // Alignment is a horizontal shift of the same pixels.
    hichi_gfx_t g;
    const int width = hichi_font_text_width(f, "Độ ẩm");
    hichi_gfx_init(&g, frame);
    hichi_gfx_clear(&g, HICHI_WHITE);
    hichi_gfx_text(&g, 200 - width / 2, 100, f, "Độ ẩm", HICHI_RED);
    hichi_gfx_init(&g, other);
    hichi_gfx_clear(&g, HICHI_WHITE);
    hichi_gfx_text_aligned(&g, 200, 100, f, "Độ ẩm", HICHI_RED, HICHI_ALIGN_CENTER);
    CHECK(memcmp(frame, other, sizeof(frame)) == 0);

    // Newline moves down one line height and back to x.
    render(f, "A\nB", frame);
    hichi_gfx_init(&g, other);
    hichi_gfx_clear(&g, HICHI_WHITE);
    hichi_gfx_text(&g, 5, 40, f, "A", HICHI_BLACK);
    hichi_gfx_text(&g, 5, 40 + f->line_height, f, "B", HICHI_BLACK);
    CHECK(memcmp(frame, other, sizeof(frame)) == 0);
}

static void test_demo_uses_all_colours(void)
{
    demo_screen_draw(frame);
    int seen[4] = {0};
    for (size_t i = 0; i < sizeof(frame); ++i) {
        for (int s = 0; s < 8; s += 2) {
            seen[(frame[i] >> s) & 3] = 1;
        }
    }
    CHECK(seen[0] && seen[1] && seen[2] && seen[3]);
}

// Fonts used by the station layout (prototype/components/hichi_station).
static void test_station_fonts(void)
{
    const hichi_font_t *vi[] = {&hichi_font_sans_12, &hichi_font_sans_bold_9, &hichi_font_sans_bold_12,
                                &hichi_font_sans_bold_16, &hichi_font_sans_bold_20};
    const int sizes[] = {12, 9, 12, 16, 20};
    for (size_t i = 0; i < sizeof(vi) / sizeof(vi[0]); ++i) {
        CHECK_EQ_INT(vi[i]->size_px, sizes[i]);
        CHECK(hichi_font_glyph(vi[i], 0x00B0) != NULL);  // °
        CHECK(hichi_font_glyph(vi[i], 0x00B7) != NULL);  // ·
        CHECK(hichi_font_glyph(vi[i], 0x2026) != NULL);  // …
        CHECK(hichi_font_glyph(vi[i], 0x1EBF) != NULL);  // ế (Tết)
    }
    CHECK_EQ_INT(hichi_font_sans_bold_digits_38.size_px, 38);
    CHECK(hichi_font_glyph(&hichi_font_sans_bold_digits_38, 0x2212) != NULL);  // −
    CHECK(hichi_font_glyph(&hichi_font_sans_bold_digits_38, 0x00B0) != NULL);
}

int main(void)
{
    test_packing();
    test_rects_against_model();
    test_extreme_coordinates();
    test_lines_and_circles();
    test_bitmaps();
    test_text();
    test_demo_uses_all_colours();
    test_station_fonts();
    if (check_failures != 0) {
        fprintf(stderr, "test_gfx: %d check(s) failed\n", check_failures);
        return 1;
    }
    printf("test_gfx: all checks passed\n");
    return 0;
}
