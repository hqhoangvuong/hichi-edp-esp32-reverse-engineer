#include "station_setup_page.h"

#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    char *out;
    size_t size, len;
    bool ok;
} page_t;

static void put(page_t *p, const char *text)
{
    const size_t n = strlen(text);
    if (!p->ok || p->len + n >= p->size) {
        p->ok = false;
        return;
    }
    memcpy(p->out + p->len, text, n + 1);
    p->len += n;
}

static void putf(page_t *p, const char *format, ...) __attribute__((format(printf, 2, 3)));
static void putf(page_t *p, const char *format, ...)
{
    char text[128];
    va_list args;
    va_start(args, format);
    const int n = vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    if (n < 0 || (size_t)n >= sizeof(text)) {
        p->ok = false;
        return;
    }
    put(p, text);
}

static void put_escaped(page_t *p, const char *text)
{
    for (; *text != '\0'; ++text) {
        switch (*text) {
        case '&':
            put(p, "&amp;");
            break;
        case '<':
            put(p, "&lt;");
            break;
        case '>':
            put(p, "&gt;");
            break;
        case '"':
            put(p, "&quot;");
            break;
        case '\'':
            put(p, "&#39;");
            break;
        default: {
            const char one[2] = {*text, '\0'};
            put(p, one);
        }
        }
    }
}

static void text_field(page_t *p, const char *label, const char *name, const char *value,
                       const char *attributes)
{
    put(p, "<label>");
    put(p, label);
    putf(p, "<input name=\"%s\" value=\"", name);
    put_escaped(p, value);
    putf(p, "\" %s></label>\n", attributes);
}

static void city_field(page_t *p, const station_settings_t *s)
{
    size_t count = 0;
    const station_city_t *cities = station_cities(&count);
    size_t selected = count;  // custom
    for (size_t i = 0; i < count; ++i) {
        if (strcmp(cities[i].latitude, s->latitude) == 0 &&
            strcmp(cities[i].longitude, s->longitude) == 0) {
            selected = i;
            break;
        }
    }
    put(p, "<label>City<select name=\"city\">\n");
    for (size_t i = 0; i < count; ++i) {
        putf(p, "<option value=\"%u\"%s>", (unsigned)i, i == selected ? " selected" : "");
        put_escaped(p, cities[i].name);
        put(p, "</option>\n");
    }
    putf(p, "<option value=\"custom\"%s>Custom (coordinates below)</option>\n</select></label>\n",
         selected == count ? " selected" : "");
}

static void holiday_fields(page_t *p, const station_settings_t *s)
{
    put(p, "<fieldset><legend>Holidays</legend>\n");
    for (int i = 0; i < STATION_HOLIDAY_COUNT; ++i) {
        putf(p, "<label><input type=\"checkbox\" name=\"h%d\" value=\"1\"%s> ", i,
             (s->holiday_mask & (1u << i)) != 0 ? " checked" : "");
        put_escaped(p, station_holiday_full_name((station_holiday_t)i));
        put(p, "</label>\n");
    }
    put(p, "</fieldset>\n");
}

static void birthday_field(page_t *p, const station_settings_t *s)
{
    put(p, "<label>Birthdays, one per line (14/12 Name or 14/12/1960 Name)"
           "<textarea name=\"birthdays\" rows=\"6\">");
    for (int i = 0; i < s->birthday_count; ++i) {
        const station_birthday_t *b = &s->birthdays[i];
        putf(p, "%02u/%02u", b->day, b->month);
        if (b->year != 0) {
            putf(p, "/%u", b->year);
        }
        put(p, " ");
        put_escaped(p, b->name);
        put(p, "\n");
    }
    put(p, "</textarea></label>\n");
}

static void head(page_t *p)
{
    put(p, "<!doctype html>\n<html lang=\"en\"><head><meta charset=\"utf-8\">\n"
           "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">\n"
           "<title>Station setup</title>\n<style>\n"
           "body{font:16px sans-serif;max-width:32em;margin:1em auto;padding:0 1em}\n"
           "label{display:block;margin:.7em 0}\n"
           "input,select,textarea{font:inherit;display:block;width:100%;box-sizing:border-box}\n"
           "input[type=checkbox]{display:inline;width:auto}\n"
           "button{font:inherit;padding:.7em 2em}\n"
           ".error{border:2px solid #c00;padding:.5em}\n"
           "</style></head><body>\n");
}

size_t station_setup_page_render(const station_settings_t *s, const char *error, char *out,
                                 size_t size)
{
    page_t p = {out, size, 0, true};
    head(&p);
    put(&p, "<h1>Set up the station</h1>\n");
    if (error != NULL) {
        put(&p, "<p class=\"error\">");
        put_escaped(&p, error);
        put(&p, "</p>\n");
    }
    put(&p, "<form method=\"post\" action=\"/save\">\n");
    text_field(&p, "Wi-Fi network (2.4 GHz)", "ssid", s->ssid, "maxlength=\"32\" required");
    text_field(&p, "Wi-Fi password (empty: keep the saved one)", "password", "",
               "type=\"password\" maxlength=\"63\" autocomplete=\"off\"");
    put(&p, "<label><input type=\"checkbox\" name=\"open\" value=\"1\"> This network has no "
            "password</label>\n");
    city_field(&p, s);
    text_field(&p, "Place name on the screen", "place", s->place, "maxlength=\"23\"");
    text_field(&p, "Latitude", "lat", s->latitude, "maxlength=\"11\"");
    text_field(&p, "Longitude", "lon", s->longitude, "maxlength=\"11\"");
    char number[16];
    snprintf(number, sizeof(number), "%u", s->start_hour);
    text_field(&p, "First update of the day (hour)", "start", number, "type=\"number\" min=\"0\" max=\"22\"");
    snprintf(number, sizeof(number), "%u", s->end_hour);
    text_field(&p, "Last update of the day (hour)", "end", number, "type=\"number\" min=\"1\" max=\"23\"");
    const int magnitude = s->temp_offset_c10 < 0 ? -s->temp_offset_c10 : s->temp_offset_c10;
    snprintf(number, sizeof(number), "%s%d.%d", s->temp_offset_c10 < 0 ? "-" : "", magnitude / 10,
             magnitude % 10);
    text_field(&p, "Indoor temperature offset (degrees C)", "offset", number, "maxlength=\"5\"");
    holiday_fields(&p, s);
    birthday_field(&p, s);
    put(&p, "<button>Save</button>\n</form>\n</body></html>\n");
    return p.ok ? p.len : 0;
}

size_t station_setup_saved_render(char *out, size_t size)
{
    page_t p = {out, size, 0, true};
    head(&p);
    put(&p, "<h1>Saved. The station restarts.</h1>\n<p>You can close this page.</p>\n"
            "</body></html>\n");
    return p.ok ? p.len : 0;
}
