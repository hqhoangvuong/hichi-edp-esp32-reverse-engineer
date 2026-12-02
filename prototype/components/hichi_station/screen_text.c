// Every user-visible string of the station screen except the sky texts
// (icons.c), so a second language can be added in one place.

#include <stdio.h>
#include <string.h>

#include "station_screen.h"
#include "station_setup_screen.h"

static const char *const MONTHS[12] = {
    "JANUARY", "FEBRUARY", "MARCH", "APRIL", "MAY", "JUNE",
    "JULY", "AUGUST", "SEPTEMBER", "OCTOBER", "NOVEMBER", "DECEMBER",
};
static const char *const MONTHS_SHORT[12] = {
    "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec",
};
static const char *const WEEKDAYS[7] = {
    "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday",
};

void station_header_text(station_date_t d, char *out, size_t size)
{
    snprintf(out, size, "%s %d · Week %d", WEEKDAYS[station_weekday(d)], d.day,
             station_iso_week(d));
}

void station_month_title(int year, int month, char *out, size_t size)
{
    snprintf(out, size, "%s %d", month >= 1 && month <= 12 ? MONTHS[month - 1] : "", year);
}

void station_bar_text(const station_next_event_t *e, char *out, size_t size)
{
    if (e == NULL) {
        snprintf(out, size, "%s", "");
    } else if (e->days_away == 0) {
        snprintf(out, size, "Today: %s", e->text);
    } else if (e->days_away == 1) {
        snprintf(out, size, "Tomorrow: %s", e->text);
    } else {
        snprintf(out, size, "Next: %s in %d days", e->text, e->days_away);
    }
}

void station_weather_lines(const station_weather_t *w, station_date_t today,
                           station_weather_lines_t *out)
{
    memset(out, 0, sizeof(*out));
    if (w->mode == STATION_WEATHER_NONE) {
        snprintf(out->line1, sizeof(out->line1), "No weather yet");
        return;
    }
    const int big = w->mode == STATION_WEATHER_CURRENT ? w->temp_c : w->high_c;
    if (big < 0) {
        // The digits font has the typographic minus, not the ASCII hyphen.
        snprintf(out->big, sizeof(out->big), "\xE2\x88\x92%d°", -big);
    } else {
        snprintf(out->big, sizeof(out->big), "%d°", big);
    }
    snprintf(out->condition, sizeof(out->condition), "%s", station_sky_text(w->sky));
    if (w->mode == STATION_WEATHER_CURRENT) {
        snprintf(out->line1, sizeof(out->line1), "%d° / %d°", w->high_c, w->low_c);
        snprintf(out->line2, sizeof(out->line2), "Rain %u%%", w->rain_pct);
    } else {
        snprintf(out->line1, sizeof(out->line1), "Tomorrow");
        snprintf(out->line2, sizeof(out->line2), "Low %d° · Rain %u%%", w->low_c, w->rain_pct);
    }
    const station_date_t f = w->fetched_date;
    if (w->stale && f.month >= 1 && f.month <= 12 && !station_date_equal(f, today)) {
        snprintf(out->line3, sizeof(out->line3), "Offline · %u %s %02u:%02u", f.day,
                 MONTHS_SHORT[f.month - 1], w->fetched_hour, w->fetched_minute);
        out->line3_red = true;
    } else if (w->stale) {
        snprintf(out->line3, sizeof(out->line3), "Offline · from %02u:%02u", w->fetched_hour,
                 w->fetched_minute);
        out->line3_red = true;
    } else {
        snprintf(out->line3, sizeof(out->line3), "%s", w->place);
    }
}

void station_indoor_texts(const station_indoor_t *in, char *temp, size_t temp_size, char *humidity,
                          size_t humidity_size)
{
    if (!in->available) {
        snprintf(temp, temp_size, "%s", "");
        snprintf(humidity, humidity_size, "%s", "");
        return;
    }
    const int magnitude = in->temp_c10 < 0 ? -in->temp_c10 : in->temp_c10;
    snprintf(temp, temp_size, "%s%d.%d°", in->temp_c10 < 0 ? "-" : "", magnitude / 10,
             magnitude % 10);
    snprintf(humidity, humidity_size, "Humidity %u%%", in->humidity_pct);
}

// Length of s without its last UTF-8 character.
static size_t drop_last_char(const char *s, size_t n)
{
    while (n > 0) {
        --n;
        if (((unsigned char)s[n] & 0xc0) != 0x80) {
            break;
        }
    }
    return n;
}

void station_fit_label(const hichi_font_t *font, const char *text, int max_width, char *out,
                       size_t size)
{
    if (size == 0) {
        return;
    }
    static const char ELLIPSIS[] = "…";
    size_t n = strlen(text);
    if (n < size && hichi_font_text_width(font, text) <= max_width) {
        memcpy(out, text, n + 1);
        return;
    }
    while (n > 0) {
        n = drop_last_char(text, n);
        while (n > 0 && text[n - 1] == ' ') {
            --n;
        }
        if (n + sizeof(ELLIPSIS) <= size) {
            memcpy(out, text, n);
            memcpy(out + n, ELLIPSIS, sizeof(ELLIPSIS));
            if (hichi_font_text_width(font, out) <= max_width) {
                return;
            }
        }
    }
    out[0] = '\0';
}

void station_clock_not_set_texts(bool configured, const char **title, const char **line1,
                                 const char **line2)
{
    *title = "Clock not set";
    *line1 = configured ? "Waiting for Wi-Fi to get the time." : "Wi-Fi is not set up.";
    *line2 = configured ? "Next try in 2 minutes." : "Hold the button for 3 seconds to set up.";
}

void station_setup_texts(const char **title, const char **join, const char **network,
                         const char **password, const char **open, const char **note)
{
    *title = "Set up the station";
    *join = "1. Join this Wi-Fi on your phone:";
    *network = "Network";
    *password = "Password";
    *open = "2. Then open:";
    *note = "This network closes after 10 minutes.";
}
