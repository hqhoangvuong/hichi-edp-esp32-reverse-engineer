// Host tests for the station settings and their saved form.

#include <stdio.h>
#include <string.h>

#include "check.h"
#include "station_settings.h"

int check_failures;

static station_settings_t full_settings(void)
{
    station_settings_t s;
    station_settings_default(&s);
    snprintf(s.ssid, sizeof(s.ssid), "Home 2.4");
    snprintf(s.password, sizeof(s.password), "correct horse");
    snprintf(s.place, sizeof(s.place), "Đà Nẵng");
    snprintf(s.latitude, sizeof(s.latitude), "16.0678");
    snprintf(s.longitude, sizeof(s.longitude), "108.2208");
    snprintf(s.airport, sizeof(s.airport), "VVTS");
    s.start_hour = 7;
    s.end_hour = 22;
    s.temp_offset_c10 = -12;
    s.holiday_mask = 0x1234u & STATION_HOLIDAYS_ALL;
    s.birthday_count = STATION_BIRTHDAYS_MAX;
    for (int i = 0; i < STATION_BIRTHDAYS_MAX; ++i) {
        station_birthday_t *b = &s.birthdays[i];
        snprintf(b->name, sizeof(b->name), "Trần Đức %c", 'A' + i % 26);
        b->day = (uint8_t)(1 + i % 28);
        b->month = (uint8_t)(1 + i % 12);
        b->year = (uint16_t)(i % 2 == 0 ? 0 : 1960 + i);
    }
    s.birthdays[0] = (station_birthday_t){"Leap", 2, 29, 1960};
    return s;
}

static bool same(const station_settings_t *a, const station_settings_t *b)
{
    if (strcmp(a->ssid, b->ssid) != 0 || strcmp(a->password, b->password) != 0 ||
        strcmp(a->place, b->place) != 0 || strcmp(a->latitude, b->latitude) != 0 ||
        strcmp(a->longitude, b->longitude) != 0 || strcmp(a->airport, b->airport) != 0 ||
        a->start_hour != b->start_hour ||
        a->end_hour != b->end_hour || a->temp_offset_c10 != b->temp_offset_c10 ||
        a->holiday_mask != b->holiday_mask || a->birthday_count != b->birthday_count) {
        return false;
    }
    for (int i = 0; i < a->birthday_count; ++i) {
        const station_birthday_t *x = &a->birthdays[i], *y = &b->birthdays[i];
        if (strcmp(x->name, y->name) != 0 || x->month != y->month || x->day != y->day ||
            x->year != y->year) {
            return false;
        }
    }
    return true;
}

static void test_default(void)
{
    station_settings_t s;
    station_settings_default(&s);
    CHECK(station_settings_check(&s) == NULL);
    CHECK(!station_settings_configured(&s));
    CHECK(strcmp(s.place, "Hanoi") == 0);
    CHECK(strcmp(s.latitude, "21.0245") == 0);
    CHECK(strcmp(s.longitude, "105.8412") == 0);
    CHECK(strcmp(s.airport, "") == 0);
    CHECK_EQ_INT(s.start_hour, 6);
    CHECK_EQ_INT(s.end_hour, 23);
    CHECK_EQ_INT(s.temp_offset_c10, 0);
    CHECK_EQ_INT(s.holiday_mask, STATION_HOLIDAYS_ALL);
    CHECK_EQ_INT(s.birthday_count, 0);
    snprintf(s.ssid, sizeof(s.ssid), "x");
    CHECK(station_settings_configured(&s));
}

static void test_round_trip(void)
{
    const station_settings_t s = full_settings();
    CHECK(station_settings_check(&s) == NULL);
    uint8_t blob[STATION_SETTINGS_BLOB_MAX];
    const size_t len = station_settings_encode(&s, blob, sizeof(blob));
    CHECK(len > 0);
    station_settings_t back;
    CHECK(station_settings_decode(blob, len, &back));
    CHECK(same(&s, &back));
    CHECK_EQ_INT(station_settings_encode(&s, blob, len), len);
    CHECK_EQ_INT(station_settings_encode(&s, blob, len - 1), 0);
}

// The largest settings the limits allow still fit the buffer the app uses.
static void test_largest_fits(void)
{
    station_settings_t s = full_settings();
    memset(s.ssid, 'a', 32);
    s.ssid[32] = '\0';
    memset(s.password, 'b', 63);
    s.password[63] = '\0';
    memset(s.place, 'c', 23);
    s.place[23] = '\0';
    snprintf(s.latitude, sizeof(s.latitude), "-89.9999999");
    snprintf(s.longitude, sizeof(s.longitude), "-179.999999");
    for (int i = 0; i < STATION_BIRTHDAYS_MAX; ++i) {
        memset(s.birthdays[i].name, 'd', 15);
        s.birthdays[i].name[15] = '\0';
    }
    CHECK(station_settings_check(&s) == NULL);
    uint8_t blob[STATION_SETTINGS_BLOB_MAX];
    const size_t len = station_settings_encode(&s, blob, sizeof(blob));
    CHECK_EQ_INT(len, 760);
    station_settings_t back;
    CHECK(station_settings_decode(blob, len, &back));
    CHECK(same(&s, &back));
}

static void expect_ok(const station_settings_t *s, int line)
{
    const char *message = station_settings_check(s);
    if (message != NULL) {
        fprintf(stderr, "line %d: unexpected \"%s\"\n", line, message);
        ++check_failures;
    }
}

static void expect_bad(const station_settings_t *s, int line)
{
    const char *message = station_settings_check(s);
    if (message == NULL || message[0] == '\0') {
        fprintf(stderr, "line %d: should be rejected\n", line);
        ++check_failures;
    }
}

#define OK_WITH(...) do { station_settings_t s = full_settings(); __VA_ARGS__; expect_ok(&s, __LINE__); } while (0)
#define BAD_WITH(...) do { station_settings_t s = full_settings(); __VA_ARGS__; expect_bad(&s, __LINE__); } while (0)
#define SET(field, text) snprintf(s.field, sizeof(s.field), "%s", text)
#define FILL(field, n) (memset(s.field, 'a', sizeof(s.field)), s.field[n] = '\0')

static void test_check(void)
{
    OK_WITH(SET(ssid, ""); SET(password, ""));
    OK_WITH(FILL(ssid, 32));
    BAD_WITH(SET(ssid, "tab\there"));
    BAD_WITH(SET(ssid, "bad\xc3"));
    OK_WITH(SET(password, ""));
    OK_WITH(FILL(password, 8));
    OK_WITH(FILL(password, 63));
    BAD_WITH(FILL(password, 7));
    BAD_WITH(SET(password, "line\nbreak"));
    BAD_WITH(SET(place, ""));
    OK_WITH(FILL(place, 23));
    BAD_WITH(SET(place, "a\x01z"));
    OK_WITH(SET(latitude, "90"); SET(longitude, "-180"));
    OK_WITH(SET(latitude, "-90"); SET(longitude, "180.0"));
    BAD_WITH(SET(latitude, "90.1"));
    BAD_WITH(SET(longitude, "180.1"));
    BAD_WITH(SET(latitude, ""));
    BAD_WITH(SET(latitude, "1e1"));
    BAD_WITH(SET(longitude, "12,5"));
    OK_WITH(SET(airport, ""));
    OK_WITH(SET(airport, "VVTS"));
    BAD_WITH(SET(airport, "VVT"));
    BAD_WITH(SET(airport, "vvts"));
    BAD_WITH(SET(airport, "VV1S"));
    BAD_WITH(memset(s.airport, 'A', sizeof(s.airport)));  // no NUL
    OK_WITH(s.start_hour = 0; s.end_hour = 23);
    OK_WITH(s.start_hour = 22; s.end_hour = 23);
    BAD_WITH(s.start_hour = 23; s.end_hour = 23);
    BAD_WITH(s.start_hour = 6; s.end_hour = 24);
    BAD_WITH(s.start_hour = 9; s.end_hour = 8);
    OK_WITH(s.temp_offset_c10 = 100);
    OK_WITH(s.temp_offset_c10 = -100);
    BAD_WITH(s.temp_offset_c10 = 101);
    BAD_WITH(s.temp_offset_c10 = -101);
    OK_WITH(s.holiday_mask = 0);
    BAD_WITH(s.holiday_mask = STATION_HOLIDAYS_ALL + 1u);
    BAD_WITH(s.birthday_count = STATION_BIRTHDAYS_MAX + 1);
    OK_WITH(s.birthdays[3] = (station_birthday_t){"abcdefghijklmno", 1, 31, 1900});
    OK_WITH(s.birthdays[3] = (station_birthday_t){"a", 12, 31, 2100});
    BAD_WITH(s.birthdays[3] = (station_birthday_t){"", 1, 1, 0});
    BAD_WITH(s.birthdays[3] = (station_birthday_t){"a", 4, 31, 0});
    BAD_WITH(s.birthdays[3] = (station_birthday_t){"a", 2, 30, 0});
    BAD_WITH(s.birthdays[3] = (station_birthday_t){"a", 0, 1, 0});
    BAD_WITH(s.birthdays[3] = (station_birthday_t){"a", 13, 1, 0});
    BAD_WITH(s.birthdays[3] = (station_birthday_t){"a", 1, 0, 0});
    BAD_WITH(s.birthdays[3] = (station_birthday_t){"a", 1, 1, 1899});
    BAD_WITH(s.birthdays[3] = (station_birthday_t){"a", 1, 1, 2101});
    BAD_WITH(memset(s.birthdays[3].name, 'a', sizeof(s.birthdays[3].name)));  // no NUL
    BAD_WITH(memset(s.ssid, 'a', sizeof(s.ssid)));
    BAD_WITH(memset(s.password, 'a', sizeof(s.password)));
    BAD_WITH(memset(s.place, 'a', sizeof(s.place)));
    BAD_WITH(memset(s.latitude, '1', sizeof(s.latitude)));
}

static void expect_rejected(const uint8_t *blob, size_t len, int line)
{
    station_settings_t out;
    memset(&out, 0xa5, sizeof(out));
    station_settings_t before = out;
    if (station_settings_decode(blob, len, &out) || memcmp(&out, &before, sizeof(out)) != 0) {
        fprintf(stderr, "line %d: not rejected, or out was touched\n", line);
        ++check_failures;
    }
}

static void test_decode_rejects(void)
{
    const station_settings_t s = full_settings();
    uint8_t blob[STATION_SETTINGS_BLOB_MAX + 1];
    const size_t len = station_settings_encode(&s, blob, STATION_SETTINGS_BLOB_MAX);
    expect_rejected(blob, 0, __LINE__);
    for (size_t n = 1; n < len; ++n) {
        expect_rejected(blob, n, __LINE__);
    }
    blob[len] = 0;
    expect_rejected(blob, len + 1, __LINE__);
    blob[0] = 0;
    expect_rejected(blob, len, __LINE__);
    blob[0] = 1;
    expect_rejected(blob, len, __LINE__);
    blob[0] = 3;
    expect_rejected(blob, len, __LINE__);
    blob[0] = 2;
    blob[1] = 200;  // ssid length past its field
    expect_rejected(blob, len, __LINE__);
    station_settings_encode(&s, blob, STATION_SETTINGS_BLOB_MAX);

    // Every single-byte change either decodes to valid settings or is refused.
    for (size_t i = 0; i < len; ++i) {
        uint8_t copy[STATION_SETTINGS_BLOB_MAX];
        memcpy(copy, blob, len);
        copy[i] ^= 0xff;
        station_settings_t out;
        if (station_settings_decode(copy, len, &out)) {
            CHECK(station_settings_check(&out) == NULL);
        }
    }
}

// The record of plan 4's app: version 1, without the airport.
static void test_decode_rejects_version_1(void)
{
    station_settings_t s = full_settings();
    s.airport[0] = '\0';
    uint8_t blob[STATION_SETTINGS_BLOB_MAX];
    size_t len = station_settings_encode(&s, blob, sizeof(blob));
    const size_t at = 1 + 5 + strlen(s.ssid) + strlen(s.password) + strlen(s.place) +
                      strlen(s.latitude) + strlen(s.longitude);
    CHECK_EQ_INT(blob[at], 0);  // the airport's length byte
    memmove(blob + at, blob + at + 1, len - at - 1);
    --len;
    blob[0] = 1;
    expect_rejected(blob, len, __LINE__);
}

// A name with an embedded NUL must not shorten what is stored.
static void test_decode_rejects_embedded_nul(void)
{
    station_settings_t s;
    station_settings_default(&s);
    snprintf(s.ssid, sizeof(s.ssid), "abcd");
    uint8_t blob[STATION_SETTINGS_BLOB_MAX];
    const size_t len = station_settings_encode(&s, blob, sizeof(blob));
    blob[3] = 0;  // 'b'
    expect_rejected(blob, len, __LINE__);
}

static void test_cities(void)
{
    size_t count = 0;
    const station_city_t *cities = station_cities(&count);
    CHECK_EQ_INT(count, 18);
    for (size_t i = 0; i < count; ++i) {
        station_settings_t s;
        station_settings_default(&s);
        snprintf(s.place, sizeof(s.place), "%s", cities[i].name);
        snprintf(s.latitude, sizeof(s.latitude), "%s", cities[i].latitude);
        snprintf(s.longitude, sizeof(s.longitude), "%s", cities[i].longitude);
        CHECK(station_settings_check(&s) == NULL);
    }
    CHECK(strcmp(cities[0].name, "Hanoi") == 0);
}

int main(void)
{
    test_default();
    test_round_trip();
    test_largest_fits();
    test_check();
    test_decode_rejects();
    test_decode_rejects_version_1();
    test_decode_rejects_embedded_nul();
    test_cities();
    if (check_failures != 0) {
        fprintf(stderr, "test_station_settings: %d check(s) failed\n", check_failures);
        return 1;
    }
    printf("test_station_settings: all checks passed\n");
    return 0;
}
