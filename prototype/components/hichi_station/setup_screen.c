#include "station_setup_screen.h"

#include <stdio.h>
#include <string.h>

#include "hichi_fonts.h"

enum { BAR_TOP = 272, RIGHT = 392 };

static const char ALPHABET[] = "abcdefghjkmnpqrstuvwxyz23456789";

static char pick(uint8_t random)
{
    return ALPHABET[random % (sizeof(ALPHABET) - 1)];
}

void station_setup_credentials(const uint8_t random[14], char ssid[11], char password[11])
{
    memcpy(ssid, "Hichi-", 6);
    for (int i = 0; i < 4; ++i) {
        ssid[6 + i] = pick(random[i]);
    }
    ssid[10] = '\0';
    for (int i = 0; i < 10; ++i) {
        password[i] = pick(random[4 + i]);
    }
    password[10] = '\0';
}

static void centred(hichi_gfx_t *g, int baseline, const hichi_font_t *font, const char *text)
{
    hichi_gfx_text_aligned(g, HICHI_GFX_WIDTH / 2, baseline, font, text, HICHI_BLACK,
                           HICHI_ALIGN_CENTER);
}

void station_setup_screen_draw(const char *ssid, const char *password, const char *address,
                               const station_power_t *power, uint8_t frame[HICHI_GFX_FRAME_BYTES])
{
    hichi_gfx_t g;
    hichi_gfx_init(&g, frame);
    hichi_gfx_clear(&g, HICHI_WHITE);
    const char *title, *join, *network, *secret, *open, *note;
    station_setup_texts(&title, &join, &network, &secret, &open, &note);
    centred(&g, 36, &hichi_font_sans_bold_20, title);
    centred(&g, 62, &hichi_font_sans_12, join);
    centred(&g, 80, &hichi_font_sans_12, network);
    centred(&g, 110, &hichi_font_sans_bold_28, ssid);
    centred(&g, 134, &hichi_font_sans_12, secret);
    centred(&g, 164, &hichi_font_sans_bold_28, password);
    centred(&g, 200, &hichi_font_sans_12, open);
    centred(&g, 230, &hichi_font_sans_bold_20, address);
    centred(&g, 258, &hichi_font_sans_12, note);
    hichi_gfx_fill_rect(&g, 0, BAR_TOP, HICHI_GFX_WIDTH, HICHI_GFX_HEIGHT - BAR_TOP, HICHI_BLACK);
    station_battery_draw(&g, RIGHT - 18, 282, power, HICHI_WHITE);
}
