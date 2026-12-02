// Layout A (docs/superpowers/specs/2026-12-01-weather-calendar-firmware-design.md
// section 5.1): weather strip y 0-59, rule 60-61, month header and weekday
// row, month grid STATION_GRID_TOP..STATION_GRID_BOTTOM, bottom bar 272-299.

#include <stdio.h>

#include "hichi_fonts.h"
#include "station_screen.h"

enum {
    RIGHT = 392,      // right text edge
    MIDDLE_X = 152,   // middle column of the weather strip
    TAB = 12,         // event tab leg length
    BAR_TOP = 272,
    BAR_BASELINE = 291,
};

static const char *const WEEKDAY_ROW[7] = {"MON", "TUE", "WED", "THU", "FRI", "SAT", "SUN"};

static void draw_weather(hichi_gfx_t *g, const station_screen_t *s)
{
    const station_weather_t *w = &s->weather;
    station_weather_lines_t lines;
    station_weather_lines(w, s->today, &lines);
    if (w->mode != STATION_WEATHER_NONE) {
        station_icon_draw(g, w->sky, 6, 5, 48);
        hichi_gfx_text(g, 58, 40, &hichi_font_sans_bold_digits_38, lines.big, HICHI_BLACK);
        hichi_gfx_text(g, 60, 56, &hichi_font_sans_12, lines.condition, HICHI_BLACK);
    }
    const hichi_font_t *f = &hichi_font_sans_12;
    const hichi_font_t *f1 = w->mode == STATION_WEATHER_TOMORROW ? &hichi_font_sans_bold_12 : f;
    hichi_gfx_text(g, MIDDLE_X, 20, f1, lines.line1, HICHI_BLACK);
    hichi_gfx_text(g, MIDDLE_X, 36, f, lines.line2, HICHI_BLACK);
    // Line 3 shares its row with the humidity text; keep 8 px clear of it.
    char temp[16], humidity[24];
    station_indoor_texts(&s->indoor, temp, sizeof(temp), humidity, sizeof(humidity));
    const int line3_right = s->indoor.available ? RIGHT - hichi_font_text_width(f, humidity) - 8
                                                : RIGHT;
    char line3[sizeof(lines.line3)];
    station_fit_label(f, lines.line3, line3_right - MIDDLE_X, line3, sizeof(line3));
    hichi_gfx_text(g, MIDDLE_X, 52, f, line3, lines.line3_red ? HICHI_RED : HICHI_BLACK);

    if (s->indoor.available) {
        hichi_gfx_text_aligned(g, RIGHT, 15, &hichi_font_sans_bold_9, "INDOOR", HICHI_BLACK,
                               HICHI_ALIGN_RIGHT);
        hichi_gfx_text_aligned(g, RIGHT, 37, &hichi_font_sans_bold_20, temp, HICHI_BLACK,
                               HICHI_ALIGN_RIGHT);
        hichi_gfx_text_aligned(g, RIGHT, 53, f, humidity, HICHI_BLACK, HICHI_ALIGN_RIGHT);
    }
    hichi_gfx_fill_rect(g, 0, 60, HICHI_GFX_WIDTH, 2, HICHI_BLACK);
}

static void draw_month_header(hichi_gfx_t *g, const station_screen_t *s)
{
    char text[64];
    station_month_title(s->today.year, s->today.month, text, sizeof(text));
    hichi_gfx_text(g, 8, 80, &hichi_font_sans_bold_16, text, HICHI_BLACK);
    station_header_text(s->today, text, sizeof(text));
    hichi_gfx_text_aligned(g, RIGHT, 80, &hichi_font_sans_12, text, HICHI_BLACK, HICHI_ALIGN_RIGHT);
    for (int col = 0; col < 7; ++col) {
        const int x0 = col * HICHI_GFX_WIDTH / 7, x1 = (col + 1) * HICHI_GFX_WIDTH / 7;
        hichi_gfx_text_aligned(g, (x0 + x1) / 2, 97, &hichi_font_sans_bold_9, WEEKDAY_ROW[col],
                               col == 6 ? HICHI_RED : HICHI_BLACK, HICHI_ALIGN_CENTER);
    }
}

// Right-angled tab in the top-right corner of the cell's inset square; on
// today's black square it gets a one-pixel white outline.
static void draw_tab(hichi_gfx_t *g, int x, int y, int w, hichi_color_t color, bool outline)
{
    const int corner_x = x + w - 3, corner_y = y + 2;
    for (int dy = 0; dy <= TAB; ++dy) {
        for (int dx = 0; dx + dy <= TAB; ++dx) {
            if (dx + dy < TAB) {
                hichi_gfx_pixel(g, corner_x - dx, corner_y + dy, color);
            } else if (outline) {
                hichi_gfx_pixel(g, corner_x - dx, corner_y + dy, HICHI_WHITE);
            }
        }
    }
}

static void draw_grid(hichi_gfx_t *g, const station_screen_t *s)
{
    const int year = s->today.year, month = s->today.month;
    station_day_mark_t marks[32];
    station_month_marks(year, month, s->holiday_mask, s->birthdays, s->birthday_count, marks);
    for (int day = 1; day <= station_days_in_month(year, month); ++day) {
        int x, y, w, h;
        station_grid_cell(year, month, day, &x, &y, &w, &h);
        const station_day_mark_t *m = &marks[day];
        const bool today = day == s->today.day;
        const bool sunday = station_weekday((station_date_t){(int16_t)year, (uint8_t)month,
                                                             (uint8_t)day}) == 6;
        hichi_gfx_set_clip(g, x, y, w, h);
        if (today) {
            hichi_gfx_fill_round_rect(g, x + 2, y + 2, w - 4, h - 4, 4, HICHI_BLACK);
        }
        if (m->count > 0) {
            draw_tab(g, x, y, w, m->holiday ? HICHI_RED : HICHI_YELLOW, today);
        }
        const hichi_color_t number = today                  ? HICHI_WHITE
                                     : m->holiday || sunday ? HICHI_RED
                                                            : HICHI_BLACK;
        char digits[4];
        snprintf(digits, sizeof(digits), "%d", day);
        // A 16 px number plus a 9 px label with stacked Vietnamese accents
        // needs more than the 28 px cells of a 6-row month: use 12 px there.
        const bool compact = m->count > 0 && h < 34;
        const int number_baseline = compact          ? y + 12
                                    : m->count > 0 ? y + h / 2 + 1
                                                   : y + h / 2 + 6;
        hichi_gfx_text_aligned(g, x + w / 2, number_baseline,
                               compact ? &hichi_font_sans_bold_12 : &hichi_font_sans_bold_16, digits,
                               number, HICHI_ALIGN_CENTER);
        if (m->count > 0) {
            char label[sizeof(m->label) + 4];
            station_fit_label(&hichi_font_sans_bold_9, m->label, w - 4, label, sizeof(label));
            const hichi_color_t color = today ? HICHI_WHITE : m->holiday ? HICHI_RED : HICHI_BLACK;
            hichi_gfx_text_aligned(g, x + w / 2, y + h - 5, &hichi_font_sans_bold_9, label, color,
                                   HICHI_ALIGN_CENTER);
        }
        hichi_gfx_reset_clip(g);
    }
}

static void draw_bar(hichi_gfx_t *g, const station_screen_t *s)
{
    hichi_gfx_fill_rect(g, 0, BAR_TOP, HICHI_GFX_WIDTH, HICHI_GFX_HEIGHT - BAR_TOP, HICHI_BLACK);
    const int battery_x = RIGHT - 18;
    station_battery_draw(g, battery_x, 282, &s->power, HICHI_WHITE);
    char time_text[8];
    snprintf(time_text, sizeof(time_text), "%02u:%02u", s->hour, s->minute);
    const int time_right = battery_x - 6;
    hichi_gfx_text_aligned(g, time_right, BAR_BASELINE, &hichi_font_sans_12, time_text,
                           HICHI_WHITE, HICHI_ALIGN_RIGHT);
    station_next_event_t next;
    if (station_next_event(s->today, s->holiday_mask, s->birthdays, s->birthday_count, &next)) {
        char text[96], fitted[96];
        station_bar_text(&next, text, sizeof(text));
        const int space = time_right - hichi_font_text_width(&hichi_font_sans_12, time_text) - 12 - 8;
        station_fit_label(&hichi_font_sans_12, text, space, fitted, sizeof(fitted));
        hichi_gfx_text(g, 8, BAR_BASELINE, &hichi_font_sans_12, fitted, HICHI_WHITE);
    }
}

void station_screen_draw(const station_screen_t *s, uint8_t frame[HICHI_GFX_FRAME_BYTES])
{
    hichi_gfx_t g;
    hichi_gfx_init(&g, frame);
    hichi_gfx_clear(&g, HICHI_WHITE);
    draw_weather(&g, s);
    draw_month_header(&g, s);
    draw_grid(&g, s);
    draw_bar(&g, s);
}

void station_clock_not_set_draw(bool configured, const station_power_t *power,
                                uint8_t frame[HICHI_GFX_FRAME_BYTES])
{
    hichi_gfx_t g;
    hichi_gfx_init(&g, frame);
    hichi_gfx_clear(&g, HICHI_WHITE);
    const char *title, *line1, *line2;
    station_clock_not_set_texts(configured, &title, &line1, &line2);
    const int centre = HICHI_GFX_WIDTH / 2;
    hichi_gfx_text_aligned(&g, centre, 145, &hichi_font_sans_bold_20, title, HICHI_BLACK,
                           HICHI_ALIGN_CENTER);
    hichi_gfx_text_aligned(&g, centre, 172, &hichi_font_sans_12, line1, HICHI_BLACK,
                           HICHI_ALIGN_CENTER);
    hichi_gfx_text_aligned(&g, centre, 190, &hichi_font_sans_12, line2, HICHI_BLACK,
                           HICHI_ALIGN_CENTER);
    hichi_gfx_fill_rect(&g, 0, BAR_TOP, HICHI_GFX_WIDTH, HICHI_GFX_HEIGHT - BAR_TOP, HICHI_BLACK);
    station_battery_draw(&g, RIGHT - 18, 282, power, HICHI_WHITE);
}
