#include "station_setup_form.h"

#include <stdio.h>
#include <string.h>

#include "station_date.h"
#include "station_metar.h"

enum {
    BIRTHDAYS_TEXT_MAX = 2048,
    LEAP_YEAR = 2024,
    YEAR_MIN = 1900,
    YEAR_MAX = 2100,
};

typedef enum { VALUE_MISSING, VALUE_OK, VALUE_BAD } value_t;

typedef struct {
    const char *body;
    size_t len;
    char *error;
    size_t error_size;
} form_t;

static bool fail(const form_t *f, const char *message)
{
    snprintf(f->error, f->error_size, "%s", message);
    return false;
}

static int hex_digit(char c)
{
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    return c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

// The decoded value of the first key; VALUE_BAD for a broken escape, a NUL or
// a value that does not fit.
static value_t find(const form_t *f, const char *key, char *out, size_t size)
{
    const size_t key_len = strlen(key);
    for (size_t pos = 0; pos < f->len;) {
        size_t end = pos;
        while (end < f->len && f->body[end] != '&') {
            ++end;
        }
        const char *const pair = f->body + pos;
        const size_t pair_len = end - pos;
        pos = end + 1;
        const bool has_equals = pair_len > key_len && pair[key_len] == '=';
        if (pair_len < key_len || strncmp(pair, key, key_len) != 0 ||
            (pair_len > key_len && !has_equals)) {
            continue;
        }
        size_t n = 0;
        for (size_t i = key_len + 1; i < pair_len; ++i) {
            char c = pair[i];
            if (c == '+') {
                c = ' ';
            } else if (c == '%') {
                if (i + 2 >= pair_len) {
                    return VALUE_BAD;
                }
                const int high = hex_digit(pair[i + 1]), low = hex_digit(pair[i + 2]);
                if (high < 0 || low < 0) {
                    return VALUE_BAD;
                }
                c = (char)(high << 4 | low);
                i += 2;
            }
            if (c == '\0' || n + 1 >= size) {
                return VALUE_BAD;
            }
            out[n++] = c;
        }
        out[n] = '\0';
        return VALUE_OK;
    }
    return VALUE_MISSING;
}

// Digits only, at most max_digits of them; -1 otherwise.
static int parse_number(const char *text, size_t len, size_t max_digits)
{
    if (len < 1 || len > max_digits) {
        return -1;
    }
    int value = 0;
    for (size_t i = 0; i < len; ++i) {
        if (text[i] < '0' || text[i] > '9') {
            return -1;
        }
        value = value * 10 + (text[i] - '0');
    }
    return value;
}

static bool parse_hours(const form_t *f, station_settings_t *s)
{
    char start[8], end[8];
    if (find(f, "start", start, sizeof(start)) != VALUE_OK ||
        find(f, "end", end, sizeof(end)) != VALUE_OK) {
        return fail(f, "Hours: choose the first and last update.");
    }
    const int first = parse_number(start, strlen(start), 2), last = parse_number(end, strlen(end), 2);
    if (first < 0 || last < 0 || first > 23 || last > 23) {
        return fail(f, "Hours: use 0 to 23.");
    }
    s->start_hour = (uint8_t)first;
    s->end_hour = (uint8_t)last;
    return true;
}

// Degrees with at most one decimal, e.g. "-1.2".
static bool parse_offset(const form_t *f, station_settings_t *s)
{
    char text[16];
    const value_t v = find(f, "offset", text, sizeof(text));
    if (v == VALUE_MISSING) {
        return true;
    }
    if (v == VALUE_OK && text[0] == '\0') {
        s->temp_offset_c10 = 0;
        return true;
    }
    const char *p = text;
    const bool negative = *p == '-';
    if (*p == '-' || *p == '+') {
        ++p;
    }
    const char *const dot = strchr(p, '.');
    const size_t whole_len = dot != NULL ? (size_t)(dot - p) : strlen(p);
    const int whole = v == VALUE_OK ? parse_number(p, whole_len, 2) : -1;
    const int tenths = dot == NULL ? 0 : parse_number(dot + 1, strlen(dot + 1), 1);
    if (whole < 0 || tenths < 0) {
        return fail(f, "Temperature offset: a number such as -1.2.");
    }
    const int c10 = whole * 10 + tenths;
    s->temp_offset_c10 = (int16_t)(negative ? -c10 : c10);
    return true;
}

static bool parse_place(const form_t *f, station_settings_t *s)
{
    char city[16], place[sizeof(s->place)];
    if (find(f, "city", city, sizeof(city)) != VALUE_OK) {
        return fail(f, "City: choose one, or custom.");
    }
    const value_t typed = find(f, "place", place, sizeof(place));
    if (typed == VALUE_BAD) {
        return fail(f, "Place: 1 to 23 bytes of plain text.");
    }
    size_t count = 0;
    const station_city_t *cities = station_cities(&count);
    if (strcmp(city, "custom") == 0) {
        char lat[sizeof(s->latitude)], lon[sizeof(s->longitude)];
        if (find(f, "lat", lat, sizeof(lat)) != VALUE_OK ||
            find(f, "lon", lon, sizeof(lon)) != VALUE_OK) {
            return fail(f, "Latitude and longitude: decimal degrees.");
        }
        snprintf(s->latitude, sizeof(s->latitude), "%s", lat);
        snprintf(s->longitude, sizeof(s->longitude), "%s", lon);
        snprintf(s->place, sizeof(s->place), "%s", typed == VALUE_OK ? place : "");
        return true;
    }
    const int index = parse_number(city, strlen(city), 2);
    if (index < 0 || (size_t)index >= count) {
        return fail(f, "City: unknown city.");
    }
    snprintf(s->latitude, sizeof(s->latitude), "%s", cities[index].latitude);
    snprintf(s->longitude, sizeof(s->longitude), "%s", cities[index].longitude);
    snprintf(s->place, sizeof(s->place), "%s",
             typed == VALUE_OK && place[0] != '\0' ? place : cities[index].name);
    return true;
}

// Four letters or empty; a missing key keeps the saved airport.
static bool parse_airport(const form_t *f, station_settings_t *s)
{
    char text[16];
    const value_t v = find(f, "airport", text, sizeof(text));
    if (v == VALUE_MISSING) {
        return true;
    }
    char *code = text;
    if (v == VALUE_OK) {
        while (*code == ' ') {
            ++code;
        }
        size_t len = strlen(code);
        while (len > 0 && code[len - 1] == ' ') {
            code[--len] = '\0';
        }
        for (size_t i = 0; i < len; ++i) {
            if (code[i] >= 'a' && code[i] <= 'z') {
                code[i] = (char)(code[i] - 'a' + 'A');
            }
        }
    }
    if (v == VALUE_BAD || (code[0] != '\0' && !station_metar_airport_ok(code))) {
        return fail(f, "Airport: four letters, for example VVTS, or empty.");
    }
    memcpy(s->airport, code, strlen(code) + 1);  // at most four letters
    return true;
}

static bool parse_wifi(const form_t *f, station_settings_t *s)
{
    char ssid[sizeof(s->ssid)], password[sizeof(s->password)], open[4];
    const value_t name = find(f, "ssid", ssid, sizeof(ssid));
    if (name == VALUE_BAD) {
        return fail(f, "Network name: at most 32 bytes of plain text.");
    }
    if (name == VALUE_MISSING || ssid[0] == '\0') {
        return fail(f, "Enter the network name.");
    }
    const value_t secret = find(f, "password", password, sizeof(password));
    if (secret == VALUE_BAD) {
        return fail(f, "Password: 8 to 63 characters.");
    }
    const bool no_password = find(f, "open", open, sizeof(open)) == VALUE_OK;
    const bool empty = secret == VALUE_MISSING || password[0] == '\0';
    if (no_password) {
        s->password[0] = '\0';
    } else if (!empty) {
        snprintf(s->password, sizeof(s->password), "%s", password);
    } else if (strcmp(s->ssid, ssid) != 0) {
        return fail(f, "Enter the password, or tick the box for no password.");
    }
    snprintf(s->ssid, sizeof(s->ssid), "%s", ssid);
    return true;
}

// "DD/MM[/YYYY] Name" without the line ending; false when it is not one.
static bool parse_birthday(const char *line, size_t len, station_birthday_t *b)
{
    size_t pos = 0;
    int part[3] = {0, 0, 0};
    int parts = 0;
    for (;;) {
        size_t digits = 0;
        while (pos + digits < len && line[pos + digits] >= '0' && line[pos + digits] <= '9') {
            ++digits;
        }
        const int value = parse_number(line + pos, digits, parts == 2 ? 4 : 2);
        if (value < 0 || (parts == 2 && digits != 4)) {
            return false;
        }
        part[parts++] = value;
        pos += digits;
        if (parts == 3 || pos >= len || line[pos] != '/') {
            break;
        }
        ++pos;
    }
    if (parts < 2 || pos >= len || line[pos] != ' ') {
        return false;
    }
    while (pos < len && line[pos] == ' ') {
        ++pos;
    }
    const size_t name_len = len - pos;
    if (name_len < 1 || name_len >= sizeof(b->name)) {
        return false;
    }
    const int day = part[0], month = part[1], year = parts == 3 ? part[2] : 0;
    if (day < 1 || day > station_days_in_month(LEAP_YEAR, month) ||
        (parts == 3 && (year < YEAR_MIN || year > YEAR_MAX))) {
        return false;
    }
    memset(b, 0, sizeof(*b));
    memcpy(b->name, line + pos, name_len);
    b->day = (uint8_t)day;
    b->month = (uint8_t)month;
    b->year = (uint16_t)year;
    return true;
}

static bool parse_birthdays(const form_t *f, station_settings_t *s)
{
    char text[BIRTHDAYS_TEXT_MAX];
    const value_t v = find(f, "birthdays", text, sizeof(text));
    if (v == VALUE_MISSING) {
        return true;
    }
    if (v == VALUE_BAD) {
        return fail(f, "Birthdays: the text is too long or unreadable.");
    }
    memset(s->birthdays, 0, sizeof(s->birthdays));
    s->birthday_count = 0;
    int line_number = 0;
    const char *p = text;
    while (*p != '\0') {
        ++line_number;
        const char *const newline = strchr(p, '\n');
        const size_t raw = newline != NULL ? (size_t)(newline - p) : strlen(p);
        size_t len = raw;
        while (len > 0 && (p[len - 1] == '\r' || p[len - 1] == ' ')) {
            --len;
        }
        size_t start = 0;
        while (start < len && p[start] == ' ') {
            ++start;
        }
        if (len > start) {
            if (s->birthday_count >= STATION_BIRTHDAYS_MAX) {
                return fail(f, "Birthdays: at most 30.");
            }
            if (!parse_birthday(p + start, len - start, &s->birthdays[s->birthday_count])) {
                char message[96];
                snprintf(message, sizeof(message),
                         "Birthdays, line %d: use 14/12 Name or 14/12/1960 Name (15 bytes).",
                         line_number);
                return fail(f, message);
            }
            ++s->birthday_count;
        }
        p += raw + (newline != NULL ? 1 : 0);
    }
    return true;
}

static void parse_holidays(const form_t *f, station_settings_t *s)
{
    s->holiday_mask = 0;
    for (int i = 0; i < STATION_HOLIDAY_COUNT; ++i) {
        char key[16], value[4];
        snprintf(key, sizeof(key), "h%d", i);
        if (find(f, key, value, sizeof(value)) == VALUE_OK && strcmp(value, "1") == 0) {
            s->holiday_mask |= 1u << i;
        }
    }
}

bool station_setup_form_apply(const char *body, size_t len, const station_settings_t *current,
                              station_settings_t *out, char *error, size_t error_size)
{
    const form_t f = {body, len, error, error_size};
    station_settings_t s = *current;
    if (!parse_wifi(&f, &s) || !parse_place(&f, &s) || !parse_airport(&f, &s) ||
        !parse_hours(&f, &s) || !parse_offset(&f, &s) || !parse_birthdays(&f, &s)) {
        return false;
    }
    parse_holidays(&f, &s);
    const char *const message = station_settings_check(&s);
    if (message != NULL) {
        return fail(&f, message);
    }
    *out = s;
    return true;
}

// ---- the fields as text ----

static void typed(const form_t *f, const char *key, char *out, size_t size)
{
    if (find(f, key, out, size) != VALUE_OK) {
        out[0] = '\0';
    }
}

void station_setup_values_from_form(const char *body, size_t len, station_setup_values_t *out)
{
    const form_t f = {body, len, NULL, 0};
    station_settings_t holidays = {0};
    memset(out, 0, sizeof(*out));
    typed(&f, "ssid", out->ssid, sizeof(out->ssid));
    typed(&f, "place", out->place, sizeof(out->place));
    typed(&f, "lat", out->latitude, sizeof(out->latitude));
    typed(&f, "lon", out->longitude, sizeof(out->longitude));
    typed(&f, "airport", out->airport, sizeof(out->airport));
    typed(&f, "start", out->start, sizeof(out->start));
    typed(&f, "end", out->end, sizeof(out->end));
    typed(&f, "offset", out->offset, sizeof(out->offset));
    typed(&f, "city", out->city, sizeof(out->city));
    typed(&f, "birthdays", out->birthdays, sizeof(out->birthdays));
    char open[4];
    out->open = find(&f, "open", open, sizeof(open)) == VALUE_OK;
    parse_holidays(&f, &holidays);
    out->holiday_mask = holidays.holiday_mask;
}

void station_setup_values_from_settings(const station_settings_t *s, station_setup_values_t *out)
{
    memset(out, 0, sizeof(*out));
    size_t count = 0;
    const station_city_t *cities = station_cities(&count);
    size_t city = count;  // custom
    for (size_t i = 0; i < count; ++i) {
        if (strcmp(cities[i].latitude, s->latitude) == 0 &&
            strcmp(cities[i].longitude, s->longitude) == 0) {
            city = i;
            break;
        }
    }
    snprintf(out->ssid, sizeof(out->ssid), "%s", s->ssid);
    if (city == count) {
        snprintf(out->city, sizeof(out->city), "custom");
    } else {
        snprintf(out->city, sizeof(out->city), "%u", (unsigned)city);
    }
    if (city == count || strcmp(s->place, cities[city].name) != 0) {
        snprintf(out->place, sizeof(out->place), "%s", s->place);
    }
    snprintf(out->latitude, sizeof(out->latitude), "%s", s->latitude);
    snprintf(out->longitude, sizeof(out->longitude), "%s", s->longitude);
    snprintf(out->airport, sizeof(out->airport), "%s", s->airport);
    snprintf(out->start, sizeof(out->start), "%u", s->start_hour);
    snprintf(out->end, sizeof(out->end), "%u", s->end_hour);
    const int magnitude = s->temp_offset_c10 < 0 ? -s->temp_offset_c10 : s->temp_offset_c10;
    snprintf(out->offset, sizeof(out->offset), "%s%d.%d", s->temp_offset_c10 < 0 ? "-" : "",
             magnitude / 10, magnitude % 10);
    out->holiday_mask = s->holiday_mask;
    size_t n = 0;
    for (int i = 0; i < s->birthday_count; ++i) {
        const station_birthday_t *b = &s->birthdays[i];
        char line[64];
        if (b->year != 0) {
            snprintf(line, sizeof(line), "%02u/%02u/%u %s\n", b->day, b->month, b->year, b->name);
        } else {
            snprintf(line, sizeof(line), "%02u/%02u %s\n", b->day, b->month, b->name);
        }
        const size_t len = strlen(line);
        if (n + len < sizeof(out->birthdays)) {
            memcpy(out->birthdays + n, line, len + 1);
            n += len;
        }
    }
}
