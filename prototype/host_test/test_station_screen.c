// Host tests for the hichi_station screen: texts, grid geometry and drawing.

#include <stdio.h>
#include <string.h>

#include "check.h"
#include "hichi_fonts.h"
#include "station_sample.h"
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
    station_weather_lines(&w, D(2026, 12, 1), &l);
    CHECK_STR(l.big, "22°");
    CHECK_STR(l.condition, "Partly cloudy");
    CHECK_STR(l.line1, "24° / 17°");
    CHECK_STR(l.line2, "Rain 20%");
    CHECK_STR(l.line3, "Hanoi");
    CHECK(!l.line3_red);

    w.stale = true;
    w.fetched_date = D(2026, 12, 1);
    w.fetched_hour = 11;
    w.fetched_minute = 0;
    station_weather_lines(&w, D(2026, 12, 1), &l);
    CHECK_STR(l.line3, "Offline · from 11:00");
    CHECK(l.line3_red);

    // Data from an earlier day says so: "from 11:00" alone would look recent.
    w.fetched_date = D(2026, 11, 30);
    station_weather_lines(&w, D(2026, 12, 1), &l);
    CHECK_STR(l.line3, "Offline · 30 Nov 11:00");
    CHECK(l.line3_red);

    w = current_weather();
    w.temp_c = -3;
    station_weather_lines(&w, D(2026, 12, 1), &l);
    CHECK_STR(l.big, "\xE2\x88\x92" "3°");

    w = current_weather();
    w.mode = STATION_WEATHER_TOMORROW;
    w.rain_pct = 60;
    w.sky = STATION_SKY_RAIN;
    station_weather_lines(&w, D(2026, 12, 1), &l);
    CHECK_STR(l.big, "24°");
    CHECK_STR(l.condition, "Rain");
    CHECK_STR(l.line1, "Tomorrow");
    CHECK_STR(l.line2, "Low 17° · Rain 60%");
    CHECK_STR(l.line3, "Hanoi");

    w.mode = STATION_WEATHER_NONE;
    station_weather_lines(&w, D(2026, 12, 1), &l);
    CHECK_STR(l.big, "");
    CHECK_STR(l.condition, "");
    CHECK_STR(l.line1, "No weather yet");
    CHECK_STR(l.line2, "");
    CHECK_STR(l.line3, "");
}

// The dated stale line must fit whole between the middle column (x 152) and
// the widest humidity text ("Humidity 100%", right-aligned at x 392, 8 px gap).
static void test_stale_line_fits(void)
{
    const int room = 392 - hichi_font_text_width(&hichi_font_sans_12, "Humidity 100%") - 8 - 152;
    for (int month = 1; month <= 12; ++month) {
        station_weather_t w = current_weather();
        w.stale = true;
        w.fetched_date = D(2026, month, 28);
        w.fetched_hour = 22;
        w.fetched_minute = 58;
        station_weather_lines_t l;
        station_weather_lines(&w, D(2026, 12, 31), &l);
        CHECK(hichi_font_text_width(&hichi_font_sans_12, l.line3) <= room);
    }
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

// ---- drawing ----

static uint8_t frame[HICHI_GFX_FRAME_BYTES];

static hichi_color_t px(int x, int y)
{
    hichi_gfx_t g;
    hichi_gfx_init(&g, frame);
    return hichi_gfx_get_pixel(&g, x, y);
}

static bool row_is(int y, hichi_color_t c)
{
    for (int x = 0; x < HICHI_GFX_WIDTH; ++x) {
        if (px(x, y) != c) {
            return false;
        }
    }
    return true;
}

static void cell_of(const station_screen_t *s, int day, int *x, int *y, int *w, int *h)
{
    station_grid_cell(s->today.year, s->today.month, day, x, y, w, h);
}

static void test_sample_screen(void)
{
    station_screen_t s;
    station_sample_model(&s);
    station_screen_draw(&s, frame);
    int x, y, w, h;
    cell_of(&s, 1, &x, &y, &w, &h);  // today
    CHECK_EQ_INT(px(x + 4, y + h / 2), HICHI_BLACK);
    cell_of(&s, 2, &x, &y, &w, &h);
    CHECK_EQ_INT(px(x + 4, y + h / 2), HICHI_WHITE);
    cell_of(&s, 14, &x, &y, &w, &h);  // Mom's birthday
    CHECK_EQ_INT(px(x + w - 6, y + 5), HICHI_YELLOW);
    cell_of(&s, 25, &x, &y, &w, &h);  // Christmas
    CHECK_EQ_INT(px(x + w - 6, y + 5), HICHI_RED);
    cell_of(&s, 6, &x, &y, &w, &h);  // Sunday without event
    int red = 0, black = 0;
    for (int yy = y; yy < y + h; ++yy) {
        for (int xx = x; xx < x + w; ++xx) {
            red += px(xx, yy) == HICHI_RED;
            black += px(xx, yy) == HICHI_BLACK;
        }
    }
    CHECK(red > 0);
    CHECK_EQ_INT(black, 0);
    CHECK(row_is(60, HICHI_BLACK));
    CHECK(row_is(61, HICHI_BLACK));
    CHECK(row_is(273, HICHI_BLACK));
    CHECK(row_is(270, HICHI_WHITE));
}

static void test_today_on_holiday(void)
{
    station_screen_t s;
    station_sample_model(&s);
    s.today = D(2026, 12, 25);
    station_screen_draw(&s, frame);
    int x, y, w, h;
    cell_of(&s, 25, &x, &y, &w, &h);
    CHECK_EQ_INT(px(x + 4, y + h / 2), HICHI_BLACK);
    CHECK_EQ_INT(px(x + w - 6, y + 5), HICHI_RED);    // tab, dx = dy = 3
    CHECK_EQ_INT(px(x + w - 9, y + 8), HICHI_WHITE);  // outline, dx = dy = 6
}

static void test_six_row_month_stays_in_grid(void)
{
    static const station_birthday_t b[] = {{"Lan", 3, 8, 0}};
    station_screen_t s;
    station_sample_model(&s);
    s.today = D(2026, 3, 31);
    s.birthdays = b;
    s.birthday_count = 1;
    station_screen_draw(&s, frame);
    int x, y, w, h;
    cell_of(&s, 31, &x, &y, &w, &h);
    CHECK_EQ_INT(px(x + 4, y + h / 2), HICHI_BLACK);
    CHECK(row_is(270, HICHI_WHITE));
    CHECK(row_is(271, HICHI_WHITE));
}

// In 6-row months (28 px cells) an accented capital in a label must not touch
// the day number: no label pixel within one pixel of a number pixel.
static void test_six_row_labels_clear_number(void)
{
    static uint8_t bare[HICHI_GFX_FRAME_BYTES];
    const int days[] = {10, 11, 17, 18, 28, 31};  // March 2026: black numbers, no holidays
    const char *names[] = {"Ánh", "Ẩn", "Ổn", "Ý"};
    for (size_t d = 0; d < sizeof(days) / sizeof(days[0]); ++d) {
        for (size_t n = 0; n < sizeof(names) / sizeof(names[0]); ++n) {
            station_birthday_t b = {"", 3, (uint8_t)days[d], 0};
            station_screen_t s;
            station_sample_model(&s);
            s.today = D(2026, 3, 2);
            s.birthdays = &b;
            s.birthday_count = 1;
            station_screen_draw(&s, bare);  // number in its labelled position, empty label
            snprintf(b.name, sizeof(b.name), "%s", names[n]);
            station_screen_draw(&s, frame);
            int x, y, w, h;
            cell_of(&s, days[d], &x, &y, &w, &h);
            CHECK_EQ_INT(h, 28);
            hichi_gfx_t gb;
            hichi_gfx_init(&gb, bare);
            int touching = 0;
            for (int yy = y; yy < y + h; ++yy) {
                for (int xx = x; xx < x + w; ++xx) {
                    const bool label = px(xx, yy) != hichi_gfx_get_pixel(&gb, xx, yy);
                    if (!label) {
                        continue;
                    }
                    for (int ny = yy - 1; ny <= yy + 1; ++ny) {
                        for (int nx = xx - 1; nx <= xx + 1; ++nx) {
                            touching += hichi_gfx_get_pixel(&gb, nx, ny) == HICHI_BLACK;
                        }
                    }
                }
            }
            if (touching != 0) {
                fprintf(stderr, "day %d label %s touches the number (%d)\n", days[d], names[n],
                        touching);
            }
            CHECK_EQ_INT(touching, 0);
        }
    }
}

// After a reset with no internet the screen must not show any date.
static void test_clock_not_set_screen(void)
{
    const char *title, *line1, *line2;
    station_clock_not_set_texts(true, &title, &line1, &line2);
    CHECK(strcmp(line1, "Waiting for Wi-Fi to get the time.") == 0);
    CHECK(strcmp(line2, "Next try in 2 minutes.") == 0);
    station_clock_not_set_texts(false, &title, &line1, &line2);
    CHECK(strcmp(title, "Clock not set") == 0);
    CHECK(strcmp(line1, "Wi-Fi is not set up.") == 0);
    CHECK(strcmp(line2, "Hold the button for 3 seconds to set up.") == 0);
    const station_power_t power = {.external = true};
    for (int configured = 0; configured <= 1; ++configured) {
        station_clock_not_set_draw(configured != 0, &power, frame);
        int black = 0;
        for (int y = 120; y <= 150; ++y) {
            for (int x = 0; x < HICHI_GFX_WIDTH; ++x) {
                black += px(x, y) == HICHI_BLACK;
            }
        }
        CHECK(black > 0);
        for (int y = 0; y < 100; ++y) {
            CHECK(row_is(y, HICHI_WHITE));
        }
        CHECK(row_is(273, HICHI_BLACK));
    }
}

static bool strip_has_black(void)
{
    for (int y = 0; y < 60; ++y) {
        for (int x = 0; x < HICHI_GFX_WIDTH; ++x) {
            if (px(x, y) == HICHI_BLACK) {
                return true;
            }
        }
    }
    return false;
}

static void test_variants_render(void)
{
    station_screen_t s;
    station_sample_model(&s);
    s.weather.mode = STATION_WEATHER_NONE;
    s.indoor.available = false;
    station_screen_draw(&s, frame);
    CHECK(strip_has_black());

    station_sample_model(&s);
    s.weather.stale = true;
    s.weather.fetched_hour = 11;
    station_screen_draw(&s, frame);
    CHECK(strip_has_black());

    station_sample_model(&s);
    s.hour = 23;
    s.weather.mode = STATION_WEATHER_TOMORROW;
    s.weather.sky = STATION_SKY_RAIN;
    station_screen_draw(&s, frame);
    CHECK(strip_has_black());

    station_sample_model(&s);
    s.weather.temp_c = -3;
    station_screen_draw(&s, frame);
    CHECK(strip_has_black());
}

int main(void)
{
    test_texts();
    test_weather_lines();
    test_stale_line_fits();
    test_indoor_texts();
    test_fit_label();
    test_grid_rows_and_cells();
    test_sample_screen();
    test_today_on_holiday();
    test_six_row_month_stays_in_grid();
    test_six_row_labels_clear_number();
    test_variants_render();
    test_clock_not_set_screen();
    if (check_failures != 0) {
        fprintf(stderr, "test_station_screen: %d check(s) failed\n", check_failures);
        return 1;
    }
    printf("test_station_screen: all checks passed\n");
    return 0;
}
