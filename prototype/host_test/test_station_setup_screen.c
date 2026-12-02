// Host tests for the setup screen and the random access-point credentials.

#include <stdio.h>
#include <string.h>

#include "check.h"
#include "hichi_fonts.h"
#include "station_setup_screen.h"

int check_failures;

static const char ALPHABET[] = "abcdefghjkmnpqrstuvwxyz23456789";
enum { CANARY = 64 };
static uint8_t buffer[CANARY + HICHI_GFX_FRAME_BYTES + CANARY];
static uint8_t *const frame = buffer + CANARY;

static hichi_color_t px(int x, int y)
{
    const uint8_t byte = frame[y * (HICHI_GFX_WIDTH / 4) + x / 4];
    return (hichi_color_t)(byte >> (6 - 2 * (x % 4)) & 3);
}

static int black_in(int x0, int x1, int y0, int y1)
{
    int n = 0;
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            n += px(x, y) == HICHI_BLACK;
        }
    }
    return n;
}

static void draw(const char *ssid, const char *password)
{
    const station_power_t power = {.external = true};
    memset(buffer, 0x5a, sizeof(buffer));
    station_setup_screen_draw(ssid, password, "http://192.168.4.1", &power, frame);
    for (int i = 0; i < CANARY; ++i) {
        CHECK_EQ_INT(buffer[i], 0x5a);
        CHECK_EQ_INT(buffer[CANARY + HICHI_GFX_FRAME_BYTES + i], 0x5a);
    }
}

static void test_credentials(void)
{
    uint8_t random[14];
    memset(random, 0, sizeof(random));
    char ssid[11], password[11];
    station_setup_credentials(random, ssid, password);
    CHECK(strcmp(ssid, "Hichi-aaaa") == 0);
    CHECK(strcmp(password, "aaaaaaaaaa") == 0);

    random[0] = 30;
    random[1] = 31;
    random[4] = 30;
    random[13] = 31;
    station_setup_credentials(random, ssid, password);
    CHECK_EQ_INT(ssid[6], '9');
    CHECK_EQ_INT(ssid[7], 'a');
    CHECK_EQ_INT(password[0], '9');
    CHECK_EQ_INT(password[9], 'a');

    for (int seed = 0; seed < 256; ++seed) {
        for (int i = 0; i < 14; ++i) {
            random[i] = (uint8_t)(seed * 7 + i * 31);
        }
        station_setup_credentials(random, ssid, password);
        CHECK_EQ_INT(strlen(ssid), 10);
        CHECK_EQ_INT(strlen(password), 10);
        CHECK(strncmp(ssid, "Hichi-", 6) == 0);
        CHECK_EQ_INT(strspn(ssid + 6, ALPHABET), 4);
        CHECK_EQ_INT(strspn(password, ALPHABET), 10);
    }
}

static void test_setup_screen(void)
{
    draw("Hichi-abcd", "k7m2xq9tzw");
    CHECK(black_in(20, 380, 18, 44) > 0);     // title
    CHECK(black_in(20, 380, 84, 118) > 0);    // network name
    CHECK(black_in(20, 380, 138, 174) > 0);   // password
    CHECK(black_in(20, 380, 210, 240) > 0);   // address
    CHECK_EQ_INT(black_in(0, 399, 273, 273), 400);  // bottom bar
    CHECK_EQ_INT(black_in(0, 399, 0, 10), 0);
}

// Different credentials give different pictures: what is drawn is what was given.
static void test_shows_what_it_is_given(void)
{
    static uint8_t first[HICHI_GFX_FRAME_BYTES];
    draw("Hichi-abcd", "k7m2xq9tzw");
    memcpy(first, frame, sizeof(first));
    draw("Hichi-abce", "k7m2xq9tzw");
    CHECK(memcmp(first, frame, sizeof(first)) != 0);
    draw("Hichi-abcd", "k7m2xq9tzx");
    CHECK(memcmp(first, frame, sizeof(first)) != 0);
}

// The widest credentials fit in bold 28 px between x 20 and 380.
static void test_widest_fits(void)
{
    CHECK(hichi_font_text_width(&hichi_font_sans_bold_28, "mmmmmmmmmm") <= 360);
    CHECK(hichi_font_text_width(&hichi_font_sans_bold_28, "wwwwwwwwww") <= 360);
    CHECK(hichi_font_text_width(&hichi_font_sans_bold_28, "Hichi-mmmm") <= 360);
    draw("Hichi-mmmm", "mmmmmmmmmm");
    CHECK_EQ_INT(black_in(0, 19, 84, 174), 0);
    CHECK_EQ_INT(black_in(381, 399, 84, 174), 0);
}

static void test_texts(void)
{
    const char *title, *join, *network, *password, *open, *note;
    station_setup_texts(&title, &join, &network, &password, &open, &note);
    CHECK(strcmp(title, "Set up the station") == 0);
    CHECK(strcmp(join, "1. Join this Wi-Fi on your phone:") == 0);
    CHECK(strcmp(network, "Network") == 0);
    CHECK(strcmp(password, "Password") == 0);
    CHECK(strcmp(open, "2. Then open:") == 0);
    CHECK(strcmp(note, "This network closes after 10 minutes.") == 0);
}

int main(void)
{
    test_credentials();
    test_setup_screen();
    test_shows_what_it_is_given();
    test_widest_fits();
    test_texts();
    if (check_failures != 0) {
        fprintf(stderr, "test_station_setup_screen: %d check(s) failed\n", check_failures);
        return 1;
    }
    printf("test_station_setup_screen: all checks passed\n");
    return 0;
}
