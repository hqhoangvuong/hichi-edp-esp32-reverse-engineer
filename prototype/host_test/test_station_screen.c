// Host tests for the hichi_station screen: texts, grid geometry and drawing.

#include <stdio.h>
#include <string.h>

#include "check.h"
#include "hichi_fonts.h"
#include "station_screen.h"

int check_failures;

#define CHECK_STR(actual, expected) do { \
    if (strcmp((actual), (expected)) != 0) { \
        fprintf(stderr, "%s:%d: CHECK failed: \"%s\" != \"%s\"\n", __FILE__, __LINE__, \
                (actual), (expected)); \
        ++check_failures; \
    } \
} while (0)

static station_date_t D(int y, int m, int d)
{
    return (station_date_t){(int16_t)y, (uint8_t)m, (uint8_t)d};
}

static bool ends_with(const char *s, const char *suffix)
{
    const size_t n = strlen(s), k = strlen(suffix);
    return n >= k && strcmp(s + n - k, suffix) == 0;
}

static bool valid_utf8(const char *s)
{
    const unsigned char *p = (const unsigned char *)s;
    while (*p != 0) {
        int extra = *p < 0x80 ? 0 : (*p & 0xe0) == 0xc0 ? 1 : (*p & 0xf0) == 0xe0 ? 2
                  : (*p & 0xf8) == 0xf0 ? 3 : -1;
        if (extra < 0) {
            return false;
        }
        ++p;
        for (int i = 0; i < extra; ++i, ++p) {
            if ((*p & 0xc0) != 0x80) {
                return false;
            }
        }
    }
    return true;
}

static void test_texts(void)
{
    char s[64];
    station_header_text(D(2026, 12, 1), s, sizeof(s));
    CHECK_STR(s, "Tuesday 1 · Week 49");
    station_month_title(2026, 12, s, sizeof(s));
    CHECK_STR(s, "DECEMBER 2026");
    station_next_event_t e = {.days_away = 0, .holiday = false};
    snprintf(e.text, sizeof(e.text), "Mom's birthday");
    station_bar_text(&e, s, sizeof(s));
    CHECK_STR(s, "Today: Mom's birthday");
    e.days_away = 1;
    snprintf(e.text, sizeof(e.text), "New Year's Day");
    station_bar_text(&e, s, sizeof(s));
    CHECK_STR(s, "Tomorrow: New Year's Day");
    e.days_away = 24;
    snprintf(e.text, sizeof(e.text), "Christmas");
    station_bar_text(&e, s, sizeof(s));
    CHECK_STR(s, "Next: Christmas in 24 days");
    station_bar_text(NULL, s, sizeof(s));
    CHECK_STR(s, "");
}

static station_weather_t current_weather(void)
{
    station_weather_t w = {
        .mode = STATION_WEATHER_CURRENT, .temp_c = 22, .high_c = 24, .low_c = 17,
        .rain_pct = 20, .sky = STATION_SKY_PARTLY_CLOUDY,
    };
    snprintf(w.place, sizeof(w.place), "Hanoi");
    return w;
}

static void test_weather_lines(void)
{
    station_weather_lines_t l;
    station_weather_t w = current_weather();
    station_weather_lines(&w, &l);
    CHECK_STR(l.big, "22°");
    CHECK_STR(l.condition, "Partly cloudy");
    CHECK_STR(l.line1, "24° / 17°");
    CHECK_STR(l.line2, "Rain 20%");
    CHECK_STR(l.line3, "Hanoi");
    CHECK(!l.line3_red);

    w.stale = true;
    w.fetched_hour = 11;
    w.fetched_minute = 0;
    station_weather_lines(&w, &l);
    CHECK_STR(l.line3, "Offline · from 11:00");
    CHECK(l.line3_red);

    w = current_weather();
    w.temp_c = -3;
    station_weather_lines(&w, &l);
    CHECK_STR(l.big, "\xE2\x88\x92" "3°");

    w = current_weather();
    w.mode = STATION_WEATHER_TOMORROW;
    w.rain_pct = 60;
    w.sky = STATION_SKY_RAIN;
    station_weather_lines(&w, &l);
    CHECK_STR(l.big, "24°");
    CHECK_STR(l.condition, "Rain");
    CHECK_STR(l.line1, "Tomorrow");
    CHECK_STR(l.line2, "Low 17° · Rain 60%");
    CHECK_STR(l.line3, "Hanoi");

    w.mode = STATION_WEATHER_NONE;
    station_weather_lines(&w, &l);
    CHECK_STR(l.big, "");
    CHECK_STR(l.condition, "");
    CHECK_STR(l.line1, "No weather yet");
    CHECK_STR(l.line2, "");
    CHECK_STR(l.line3, "");
}

static void test_indoor_texts(void)
{
    char t[16], h[24];
    const struct { int16_t c10; const char *expected; } cases[] = {
        {254, "25.4°"}, {-4, "-0.4°"}, {-15, "-1.5°"}, {0, "0.0°"},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        const station_indoor_t in = {true, cases[i].c10, 62};
        station_indoor_texts(&in, t, sizeof(t), h, sizeof(h));
        CHECK_STR(t, cases[i].expected);
        CHECK_STR(h, "Humidity 62%");
    }
}

static void test_fit_label(void)
{
    const hichi_font_t *f = &hichi_font_sans_bold_9;
    char s[40];
    station_fit_label(f, "Christmas", 53, s, sizeof(s));
    CHECK_STR(s, "Christmas");
    station_fit_label(f, "Reunification", 40, s, sizeof(s));
    CHECK(ends_with(s, "…"));
    CHECK(hichi_font_text_width(f, s) <= 40);
    station_fit_label(f, "Nguyễn Thị Minh", 30, s, sizeof(s));
    CHECK(ends_with(s, "…"));
    CHECK(hichi_font_text_width(f, s) <= 30);
    CHECK(valid_utf8(s));
    station_fit_label(f, "Tết", 53, s, sizeof(s));
    CHECK_STR(s, "Tết");
}

static void expect_cell(int year, int month, int day, int x, int y, int w, int h)
{
    int cx, cy, cw, ch;
    station_grid_cell(year, month, day, &cx, &cy, &cw, &ch);
    CHECK_EQ_INT(cx, x);
    CHECK_EQ_INT(cy, y);
    CHECK_EQ_INT(cw, w);
    CHECK_EQ_INT(ch, h);
}

static void test_grid_rows_and_cells(void)
{
    CHECK_EQ_INT(station_grid_rows(2026, 12), 5);
    CHECK_EQ_INT(station_grid_rows(2026, 3), 6);
    CHECK_EQ_INT(station_grid_rows(2026, 8), 6);
    CHECK_EQ_INT(station_grid_rows(2026, 11), 6);
    CHECK_EQ_INT(station_grid_rows(2027, 2), 4);
    expect_cell(2026, 12, 1, 57, 100, 57, 34);
    expect_cell(2026, 12, 31, 171, 236, 57, 34);
    expect_cell(2026, 3, 31, 57, 240, 57, 28);
    expect_cell(2027, 2, 28, 342, 226, 58, 42);
    for (int year = 2026; year <= 2027; ++year) {
        for (int month = 1; month <= 12; ++month) {
            for (int day = 1; day <= station_days_in_month(year, month); ++day) {
                int x, y, w, h;
                station_grid_cell(year, month, day, &x, &y, &w, &h);
                CHECK(y >= STATION_GRID_TOP && y + h <= STATION_GRID_BOTTOM);
                CHECK(x >= 0 && x + w <= HICHI_GFX_WIDTH);
            }
        }
    }
}

int main(void)
{
    test_texts();
    test_weather_lines();
    test_indoor_texts();
    test_fit_label();
    test_grid_rows_and_cells();
    if (check_failures != 0) {
        fprintf(stderr, "test_station_screen: %d check(s) failed\n", check_failures);
        return 1;
    }
    printf("test_station_screen: all checks passed\n");
    return 0;
}
