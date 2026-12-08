#include "station_settings.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "station_date.h"
#include "station_forecast.h"
#include "station_metar.h"

enum {
    VERSION = 2,  // 2 added the airport; 1 is refused
    PASSWORD_MIN = 8,  // WPA2
    OFFSET_LIMIT_C10 = 100,
    YEAR_MIN = 1900,
    YEAR_MAX = 2100,
    LEAP_YEAR = 2024,  // birthdays may be on 29 February
};

static const station_city_t CITIES[] = {
    {"Hanoi", "21.0245", "105.8412"},
    {"Ho Chi Minh City", "10.8230", "106.6296"},
    {"Da Nang", "16.0678", "108.2208"},
    {"Hai Phong", "20.8648", "106.6834"},
    {"Can Tho", "10.0371", "105.7883"},
    {"Hue", "16.4619", "107.5955"},
    {"Nha Trang", "12.2451", "109.1943"},
    {"Da Lat", "11.9465", "108.4419"},
    {"Vinh", "18.6734", "105.6923"},
    {"Buon Ma Thuot", "12.6675", "108.0378"},
    {"Vung Tau", "10.3460", "107.0843"},
    {"Ha Long", "20.9505", "107.0734"},
    {"Thai Nguyen", "21.5942", "105.8482"},
    {"Bien Hoa", "10.9447", "106.8243"},
    {"Phan Thiet", "10.9289", "108.1021"},
    {"Pleiku", "13.9833", "108.0000"},
    {"Thanh Hoa", "19.8000", "105.7667"},
    {"Nam Dinh", "20.4339", "106.1773"},
};

const station_city_t *station_cities(size_t *count)
{
    *count = sizeof(CITIES) / sizeof(CITIES[0]);
    return CITIES;
}

void station_settings_default(station_settings_t *s)
{
    memset(s, 0, sizeof(*s));
    snprintf(s->place, sizeof(s->place), "%s", CITIES[0].name);
    snprintf(s->latitude, sizeof(s->latitude), "%s", CITIES[0].latitude);
    snprintf(s->longitude, sizeof(s->longitude), "%s", CITIES[0].longitude);
    s->start_hour = 6;
    s->end_hour = 23;
    s->holiday_mask = STATION_HOLIDAYS_ALL;
}

bool station_settings_configured(const station_settings_t *s)
{
    return s->ssid[0] != '\0';
}

// ---- checks ----

// Length of a NUL-terminated field, or -1 when it has no NUL, is not valid
// UTF-8 or holds a control character.
static int text_length(const char *text, size_t capacity)
{
    const char *end = memchr(text, '\0', capacity);
    if (end == NULL) {
        return -1;
    }
    const unsigned char *p = (const unsigned char *)text;
    const size_t len = (size_t)(end - text);
    for (size_t i = 0; i < len;) {
        const unsigned char c = p[i];
        if (c < 0x20 || c == 0x7f) {
            return -1;
        }
        size_t extra = 0;
        uint32_t min = 0, code = c;
        if (c < 0x80) {
            ++i;
            continue;
        } else if (c >= 0xc2 && c <= 0xdf) {
            extra = 1;
            min = 0x80;
            code = c & 0x1fu;
        } else if (c >= 0xe0 && c <= 0xef) {
            extra = 2;
            min = 0x800;
            code = c & 0x0fu;
        } else if (c >= 0xf0 && c <= 0xf4) {
            extra = 3;
            min = 0x10000;
            code = c & 0x07u;
        } else {
            return -1;
        }
        if (i + extra >= len) {
            return -1;
        }
        for (size_t k = 1; k <= extra; ++k) {
            if ((p[i + k] & 0xc0u) != 0x80u) {
                return -1;
            }
            code = code << 6 | (p[i + k] & 0x3fu);
        }
        if (code < min || code > 0x10ffff || (code >= 0xd800 && code <= 0xdfff)) {
            return -1;
        }
        i += extra + 1;
    }
    return (int)len;
}

static bool coordinates_ok(const station_settings_t *s)
{
    if (text_length(s->latitude, sizeof(s->latitude)) < 0 ||
        text_length(s->longitude, sizeof(s->longitude)) < 0) {
        return false;
    }
    char url[512];
    if (!station_forecast_url(s->latitude, s->longitude, url, sizeof(url))) {
        return false;
    }
    const double latitude = strtod(s->latitude, NULL), longitude = strtod(s->longitude, NULL);
    return latitude >= -90 && latitude <= 90 && longitude >= -180 && longitude <= 180;
}

static bool birthday_ok(const station_birthday_t *b)
{
    const int name = text_length(b->name, sizeof(b->name));
    return name >= 1 && b->day >= 1 && b->day <= station_days_in_month(LEAP_YEAR, b->month) &&
           (b->year == 0 || (b->year >= YEAR_MIN && b->year <= YEAR_MAX));
}

const char *station_settings_check(const station_settings_t *s)
{
    if (text_length(s->ssid, sizeof(s->ssid)) < 0) {
        return "Network name: at most 32 bytes of plain text.";
    }
    const int password = text_length(s->password, sizeof(s->password));
    if (password < 0 || (password > 0 && password < PASSWORD_MIN)) {
        return "Password: 8 to 63 characters, or none for an open network.";
    }
    if (text_length(s->place, sizeof(s->place)) < 1) {
        return "Place: 1 to 23 bytes of plain text.";
    }
    if (!coordinates_ok(s)) {
        return "Latitude and longitude: decimal degrees, for example 21.02 and 105.84.";
    }
    if (s->airport[0] != '\0' && !station_metar_airport_ok(s->airport)) {
        return "Airport: four letters, for example VVTS, or empty.";
    }
    if (s->end_hour > 23 || s->start_hour >= s->end_hour) {
        return "Hours: the first update must be before the last, up to 23.";
    }
    if (s->temp_offset_c10 < -OFFSET_LIMIT_C10 || s->temp_offset_c10 > OFFSET_LIMIT_C10) {
        return "Temperature offset: -10.0 to 10.0.";
    }
    if ((s->holiday_mask & ~STATION_HOLIDAYS_ALL) != 0) {
        return "Holidays: unknown holiday.";
    }
    if (s->birthday_count > STATION_BIRTHDAYS_MAX) {
        return "Birthdays: at most 30.";
    }
    for (int i = 0; i < s->birthday_count; ++i) {
        if (!birthday_ok(&s->birthdays[i])) {
            return "Birthdays: a name of 1 to 15 bytes and a real date.";
        }
    }
    return NULL;
}

// ---- saved form ----

typedef struct {
    uint8_t *out;
    size_t size, len;
    bool ok;
} writer_t;

static void put(writer_t *w, uint8_t byte)
{
    if (w->len >= w->size) {
        w->ok = false;
        return;
    }
    w->out[w->len++] = byte;
}

static void put_u16(writer_t *w, uint16_t v)
{
    put(w, (uint8_t)(v & 0xff));
    put(w, (uint8_t)(v >> 8));
}

static void put_text(writer_t *w, const char *text, size_t capacity)
{
    size_t len = 0;
    while (len < capacity - 1 && text[len] != '\0') {
        ++len;
    }
    put(w, (uint8_t)len);
    for (size_t i = 0; i < len; ++i) {
        put(w, (uint8_t)text[i]);
    }
}

size_t station_settings_encode(const station_settings_t *s, uint8_t *out, size_t size)
{
    writer_t w = {out, size, 0, true};
    put(&w, VERSION);
    put_text(&w, s->ssid, sizeof(s->ssid));
    put_text(&w, s->password, sizeof(s->password));
    put_text(&w, s->place, sizeof(s->place));
    put_text(&w, s->latitude, sizeof(s->latitude));
    put_text(&w, s->longitude, sizeof(s->longitude));
    put_text(&w, s->airport, sizeof(s->airport));
    put(&w, s->start_hour);
    put(&w, s->end_hour);
    put_u16(&w, (uint16_t)s->temp_offset_c10);
    put_u16(&w, (uint16_t)(s->holiday_mask & 0xffff));
    put_u16(&w, (uint16_t)(s->holiday_mask >> 16));
    put(&w, s->birthday_count);
    for (int i = 0; i < s->birthday_count && i < STATION_BIRTHDAYS_MAX; ++i) {
        const station_birthday_t *b = &s->birthdays[i];
        put_text(&w, b->name, sizeof(b->name));
        put(&w, b->month);
        put(&w, b->day);
        put_u16(&w, b->year);
    }
    return w.ok ? w.len : 0;
}

typedef struct {
    const uint8_t *data;
    size_t len, pos;
    bool ok;
} reader_t;

static uint8_t get(reader_t *r)
{
    if (r->pos >= r->len) {
        r->ok = false;
        return 0;
    }
    return r->data[r->pos++];
}

static uint16_t get_u16(reader_t *r)
{
    const uint16_t low = get(r);
    return (uint16_t)(low | (uint16_t)(get(r) << 8));
}

static void get_text(reader_t *r, char *out, size_t capacity)
{
    const size_t len = get(r);
    if (!r->ok || len >= capacity || r->len - r->pos < len ||
        memchr(r->data + r->pos, '\0', len) != NULL) {
        r->ok = false;
        return;
    }
    memcpy(out, r->data + r->pos, len);
    out[len] = '\0';
    r->pos += len;
}

bool station_settings_decode(const uint8_t *data, size_t len, station_settings_t *out)
{
    reader_t r = {data, len, 0, true};
    station_settings_t s;
    memset(&s, 0, sizeof(s));
    if (get(&r) != VERSION || !r.ok) {
        return false;
    }
    get_text(&r, s.ssid, sizeof(s.ssid));
    get_text(&r, s.password, sizeof(s.password));
    get_text(&r, s.place, sizeof(s.place));
    get_text(&r, s.latitude, sizeof(s.latitude));
    get_text(&r, s.longitude, sizeof(s.longitude));
    get_text(&r, s.airport, sizeof(s.airport));
    s.start_hour = get(&r);
    s.end_hour = get(&r);
    s.temp_offset_c10 = (int16_t)get_u16(&r);
    s.holiday_mask = get_u16(&r);
    s.holiday_mask |= (uint32_t)get_u16(&r) << 16;
    s.birthday_count = get(&r);
    if (!r.ok || s.birthday_count > STATION_BIRTHDAYS_MAX) {
        return false;
    }
    for (int i = 0; i < s.birthday_count && r.ok; ++i) {
        station_birthday_t *b = &s.birthdays[i];
        get_text(&r, b->name, sizeof(b->name));
        b->month = get(&r);
        b->day = get(&r);
        b->year = get_u16(&r);
    }
    if (!r.ok || r.pos != r.len || station_settings_check(&s) != NULL) {
        return false;
    }
    *out = s;
    return true;
}
