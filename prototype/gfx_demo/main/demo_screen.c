#include "demo_screen.h"

#include "hichi_fonts.h"

static void sun(hichi_gfx_t *g, int cx, int cy, int r)
{
    static const signed char rays[8][2] = {
        {0, -1}, {1, -1}, {1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1},
    };
    for (int i = 0; i < 8; ++i) {
        const int inner = r + 2 + r / 4, outer = inner + (r * 2 / 3 > 4 ? r * 2 / 3 : 4);
        const int diag = (rays[i][0] != 0 && rays[i][1] != 0);
        const int a = diag ? inner * 7 / 10 : inner, b = diag ? outer * 7 / 10 : outer;
        hichi_gfx_thick_line(g, cx + rays[i][0] * a, cy + rays[i][1] * a,
                             cx + rays[i][0] * b, cy + rays[i][1] * b, 3, HICHI_BLACK);
    }
    hichi_gfx_fill_circle(g, cx, cy, r + 2, HICHI_BLACK);
    hichi_gfx_fill_circle(g, cx, cy, r, HICHI_YELLOW);
}

static void cloud(hichi_gfx_t *g, int x, int y, int s)
{
    // Outline pass in black, then the same shapes inset in white.
    for (int pass = 0; pass < 2; ++pass) {
        const int d = pass == 0 ? 2 : 0;
        const hichi_color_t c = pass == 0 ? HICHI_BLACK : HICHI_WHITE;
        hichi_gfx_fill_circle(g, x + s, y, s / 2 + d + 2, c);
        hichi_gfx_fill_circle(g, x + s * 2, y - s / 3, s * 2 / 3 + d, c);
        hichi_gfx_fill_circle(g, x + s * 3, y + s / 8, s / 2 + d, c);
        hichi_gfx_fill_round_rect(g, x + s / 2 - d, y, s * 3 - 1 + 2 * d, s / 2 + 2 + d, s / 4,
                                  c);
    }
}

static void forecast(hichi_gfx_t *g, int x, const char *day, const char *range, int icon)
{
    hichi_gfx_rect(g, x, 232, 96, 62, HICHI_BLACK);
    hichi_gfx_text_aligned(g, x + 48, 250, &hichi_font_sans_14, day, HICHI_BLACK,
                           HICHI_ALIGN_CENTER);
    if (icon == 0) {
        sun(g, x + 22, 272, 6);
    } else {
        cloud(g, x + 8, 274, 9);
    }
    hichi_gfx_text(g, x + 44, 280, &hichi_font_sans_14, range, HICHI_BLACK);
}

void demo_screen_draw(uint8_t frame[HICHI_GFX_FRAME_BYTES])
{
    hichi_gfx_t gfx;
    hichi_gfx_t *g = &gfx;
    hichi_gfx_init(g, frame);
    hichi_gfx_clear(g, HICHI_WHITE);

    // Header bar.
    hichi_gfx_fill_rect(g, 0, 0, 400, 34, HICHI_BLACK);
    hichi_gfx_text(g, 10, 24, &hichi_font_sans_20, "Chủ Nhật, 01/01/2023", HICHI_WHITE);
    hichi_gfx_text_aligned(g, 390, 24, &hichi_font_sans_20, "Hà Nội", HICHI_YELLOW,
                           HICHI_ALIGN_RIGHT);

    // Weather (left).
    sun(g, 44, 76, 14);
    cloud(g, 30, 96, 16);
    hichi_gfx_text(g, 104, 120, &hichi_font_sans_bold_digits_72, "28°", HICHI_BLACK);
    hichi_gfx_text(g, 14, 150, &hichi_font_sans_20, "Mây rải rác", HICHI_BLACK);
    hichi_gfx_text(g, 14, 172, &hichi_font_sans_14, "Cảm giác 30°  ·  Độ ẩm 72%", HICHI_BLACK);
    hichi_gfx_text(g, 14, 192, &hichi_font_sans_14, "Gió 3,1 m/s  ·  Trong nhà 26,5°C",
                   HICHI_BLACK);

    // Calendar (right). Sundays in red, as on Vietnamese wall calendars.
    hichi_gfx_vline(g, 262, 44, 160, HICHI_BLACK);
    hichi_gfx_text_aligned(g, 331, 120, &hichi_font_sans_bold_digits_72, "01", HICHI_RED,
                           HICHI_ALIGN_CENTER);
    hichi_gfx_text_aligned(g, 331, 150, &hichi_font_sans_bold_28, "Tháng 1", HICHI_BLACK,
                           HICHI_ALIGN_CENTER);
    hichi_gfx_fill_round_rect(g, 272, 160, 118, 42, 8, HICHI_RED);
    hichi_gfx_text_aligned(g, 331, 178, &hichi_font_sans_14, "Âm lịch 10/12", HICHI_WHITE,
                           HICHI_ALIGN_CENTER);
    hichi_gfx_text_aligned(g, 331, 196, &hichi_font_sans_14, "Nhâm Dần", HICHI_YELLOW,
                           HICHI_ALIGN_CENTER);

    // Diacritics sample and forecast strip.
    hichi_gfx_hline(g, 10, 208, 380, HICHI_BLACK);
    hichi_gfx_text(g, 10, 226, &hichi_font_sans_14, "Tiếng Việt: ẤẦẨẪẬ ếềểễệ ỡợ ữự ỳỷỹỵ đĐ",
                   HICHI_RED);
    forecast(g, 4, "Thứ Hai", "29°/21°", 0);
    forecast(g, 102, "Thứ Ba", "27°/20°", 1);
    forecast(g, 200, "Thứ Tư", "25°/19°", 1);
    forecast(g, 298, "Thứ Năm", "30°/22°", 0);
}

void demo_test_pattern_draw(uint8_t frame[HICHI_GFX_FRAME_BYTES])
{
    hichi_gfx_t g;
    hichi_gfx_init(&g, frame);
    hichi_gfx_fill_rect(&g, 0, 0, 200, 150, HICHI_BLACK);
    hichi_gfx_fill_rect(&g, 200, 0, 200, 150, HICHI_WHITE);
    hichi_gfx_fill_rect(&g, 0, 150, 200, 150, HICHI_YELLOW);
    hichi_gfx_fill_rect(&g, 200, 150, 200, 150, HICHI_RED);
    // White L, as in prototype/main/display_test.c.
    hichi_gfx_fill_rect(&g, 24, 24, 16, 52, HICHI_WHITE);
    hichi_gfx_fill_rect(&g, 24, 60, 56, 16, HICHI_WHITE);
}
