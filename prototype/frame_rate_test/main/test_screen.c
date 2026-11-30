#include "test_screen.h"

#include <stdio.h>

#include "hichi_fonts.h"

void test_screen_draw(uint8_t frame[HICHI_GFX_FRAME_BYTES], const char *hz, int step, int steps,
                      uint8_t pll)
{
    hichi_gfx_t g;
    hichi_gfx_init(&g, frame);
    hichi_gfx_clear(&g, HICHI_WHITE);

    const int pen = hichi_gfx_text(&g, 12, 80, &hichi_font_sans_bold_digits_72, hz, HICHI_BLACK);
    hichi_gfx_text(&g, pen + 6, 80, &hichi_font_sans_bold_28, "Hz", HICHI_BLACK);
    char line[40];
    snprintf(line, sizeof(line), "Step %d/%d, PLL 0x%02x", step, steps, pll);
    hichi_gfx_text_aligned(&g, 388, 42, &hichi_font_sans_20, line, HICHI_BLACK, HICHI_ALIGN_RIGHT);
    hichi_gfx_text_aligned(&g, 388, 74, &hichi_font_sans_20,
                           pll == 0x02 ? "stock rate" : "frame-rate test", HICHI_RED,
                           HICHI_ALIGN_RIGHT);

    static const hichi_color_t fields[] = {HICHI_BLACK, HICHI_WHITE, HICHI_YELLOW, HICHI_RED};
    for (int i = 0; i < 4; ++i) {
        hichi_gfx_fill_rect(&g, i * 100, 96, 100, 104, fields[i]);
    }
    hichi_gfx_rect(&g, 100, 96, 100, 104, HICHI_BLACK);

    hichi_gfx_text(&g, 12, 226, &hichi_font_sans_20, "Đỏ: chữ đỏ trên nền trắng", HICHI_RED);
    hichi_gfx_fill_rect(&g, 0, 236, 400, 32, HICHI_BLACK);
    hichi_gfx_text(&g, 12, 259, &hichi_font_sans_20, "Vàng: chữ vàng trên nền đen", HICHI_YELLOW);
    hichi_gfx_fill_rect(&g, 0, 268, 400, 32, HICHI_YELLOW);
    const int x = hichi_gfx_text(&g, 12, 291, &hichi_font_sans_20, "Đen ", HICHI_BLACK);
    hichi_gfx_text(&g, x, 291, &hichi_font_sans_20, "và đỏ trên nền vàng", HICHI_RED);
}
