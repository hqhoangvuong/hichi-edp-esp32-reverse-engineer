// Host tests for the Open-Meteo request, reply parser and weather building.
// Run from prototype/host_test (fixtures/ is relative to it).

#include <stdio.h>
#include <string.h>

#include "check.h"
#include "station_forecast.h"

int check_failures;

#define CHECK_STR(actual, expected) do { \
    if (strcmp((actual), (expected)) != 0) { \
        fprintf(stderr, "%s:%d: CHECK failed: \"%s\" != \"%s\"\n", __FILE__, __LINE__, \
                (actual), (expected)); \
        ++check_failures; \
    } \
} while (0)

static char hanoi[2048];
static size_t hanoi_len;

static size_t read_fixture(const char *path, char *buf, size_t size)
{
    FILE *f = fopen(path, "rb");
    if (f == NULL) {
        perror(path);
        ++check_failures;
        return 0;
    }
    const size_t n = fread(buf, 1, size - 1, f);
    fclose(f);
    buf[n] = '\0';
    return n;
}

// src with the first `from` replaced by `to`.
static size_t replaced(const char *src, const char *from, const char *to, char *out, size_t size)
{
    const char *at = strstr(src, from);
    CHECK(at != NULL);
    if (at == NULL) {
        out[0] = '\0';
        return 0;
    }
    const int n = snprintf(out, size, "%.*s%s%s", (int)(at - src), src, to, at + strlen(from));
    return n < 0 ? 0 : (size_t)n;
}

static bool same_date(station_date_t d, int y, int m, int day)
{
    return d.year == y && d.month == m && d.day == day;
}

static void test_url(void)
{
    char url[512];
    CHECK(station_forecast_url("21.0245", "105.8412", url, sizeof(url)));
    CHECK_STR(url, "https://api.open-meteo.com/v1/forecast?latitude=21.0245&longitude=105.8412"
                   "&current=temperature_2m,weather_code&daily=weather_code,temperature_2m_max,"
                   "temperature_2m_min,precipitation_probability_max&timezone=Asia%2FBangkok"
                   "&forecast_days=2");
    CHECK(!station_forecast_url("21.0&x=1", "105.8412", url, sizeof(url)));
    CHECK(!station_forecast_url("", "105.8412", url, sizeof(url)));
    CHECK(!station_forecast_url("1e5", "105.8412", url, sizeof(url)));
    char small[64];
    CHECK(!station_forecast_url("21.0245", "105.8412", small, sizeof(small)));
}

static void test_wmo(void)
{
    const struct { int code; station_sky_t sky; } cases[] = {
        {0, STATION_SKY_CLEAR}, {1, STATION_SKY_PARTLY_CLOUDY}, {2, STATION_SKY_PARTLY_CLOUDY},
        {3, STATION_SKY_CLOUDY}, {45, STATION_SKY_FOG}, {48, STATION_SKY_FOG},
        {51, STATION_SKY_DRIZZLE}, {57, STATION_SKY_DRIZZLE}, {61, STATION_SKY_RAIN},
        {67, STATION_SKY_RAIN}, {80, STATION_SKY_RAIN}, {82, STATION_SKY_RAIN},
        {71, STATION_SKY_CLOUDY}, {95, STATION_SKY_THUNDER}, {99, STATION_SKY_THUNDER},
        {-1, STATION_SKY_CLOUDY}, {1000, STATION_SKY_CLOUDY},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        CHECK_EQ_INT(station_sky_from_wmo(cases[i].code), cases[i].sky);
    }
}

static void test_parse_hanoi(void)
{
    station_forecast_t f;
    CHECK(station_forecast_parse(hanoi, hanoi_len, &f));
    CHECK(same_date(f.day[0], 2026, 12, 2));
    CHECK(same_date(f.day[1], 2026, 12, 3));
    CHECK_EQ_INT(f.temp_c, 22);
    CHECK_EQ_INT(f.sky_now, STATION_SKY_DRIZZLE);
    CHECK_EQ_INT(f.high_c[0], 28);
    CHECK_EQ_INT(f.high_c[1], 28);
    CHECK_EQ_INT(f.low_c[0], 22);
    CHECK_EQ_INT(f.low_c[1], 22);
    CHECK_EQ_INT(f.rain_pct[0], 76);
    CHECK_EQ_INT(f.rain_pct[1], 47);
    CHECK_EQ_INT(f.sky[0], STATION_SKY_DRIZZLE);
    CHECK_EQ_INT(f.sky[1], STATION_SKY_DRIZZLE);
}

static void test_parse_rounding_and_null(void)
{
    static const char reply[] =
        "{\"current\":{\"temperature_2m\":-3.5,\"weather_code\":0},\"daily\":{\"time\":"
        "[\"2026-12-02\",\"2026-12-03\"],\"weather_code\":[3,61],\"temperature_2m_max\":"
        "[24.5,23.4],\"temperature_2m_min\":[-0.5,16.6],\"precipitation_probability_max\":"
        "[null,130]}}";
    station_forecast_t f;
    CHECK(station_forecast_parse(reply, sizeof(reply) - 1, &f));
    CHECK_EQ_INT(f.temp_c, -4);
    CHECK_EQ_INT(f.high_c[0], 25);
    CHECK_EQ_INT(f.high_c[1], 23);
    CHECK_EQ_INT(f.low_c[0], -1);
    CHECK_EQ_INT(f.low_c[1], 17);
    CHECK_EQ_INT(f.rain_pct[0], 0);
    CHECK_EQ_INT(f.rain_pct[1], 100);
    CHECK_EQ_INT(f.sky_now, STATION_SKY_CLEAR);
    CHECK_EQ_INT(f.sky[0], STATION_SKY_CLOUDY);
    CHECK_EQ_INT(f.sky[1], STATION_SKY_RAIN);
}

static void expect_rejected(const char *json, size_t len, const char *what)
{
    station_forecast_t f, before;
    memset(&f, 0xa5, sizeof(f));
    memcpy(&before, &f, sizeof(f));
    if (station_forecast_parse(json, len, &f)) {
        fprintf(stderr, "accepted: %s\n", what);
        ++check_failures;
    }
    CHECK(memcmp(&f, &before, sizeof(f)) == 0);
}

static void test_parse_rejects(void)
{
    static char err[256], buf[4096];
    const size_t err_len = read_fixture("fixtures/open_meteo_error.json", err, sizeof(err));
    expect_rejected(err, err_len, "error reply");
    expect_rejected(hanoi, 300, "cut at 300 bytes");
    size_t n = replaced(hanoi, "\"daily\":{", "\"dayly\":{", buf, sizeof(buf));
    expect_rejected(buf, n, "daily renamed");
    n = replaced(hanoi, "[\"2026-12-02\",\"2026-12-03\"]", "[\"2026-12-02\"]", buf, sizeof(buf));
    expect_rejected(buf, n, "one day only");
    n = replaced(hanoi, "\"temperature_2m\":22.2", "\"temperature_2m\":200.0", buf, sizeof(buf));
    expect_rejected(buf, n, "temperature 200");
    char pad[1024] = "{\"pad\":[0";
    for (int i = 1; i < 200; ++i) {
        strcat(pad, ",0");
    }
    strcat(pad, "],");
    n = replaced(hanoi, "{", pad, buf, sizeof(buf));
    expect_rejected(buf, n, "token overflow");
}

// ---- weather for the screen ----

// UTC seconds of a UTC+7 local time.
static int64_t L(int y, int m, int d, int h, int min)
{
    const station_date_t date = {(int16_t)y, (uint8_t)m, (uint8_t)d};
    return (int64_t)station_days_from_civil(date) * 86400 + h * 3600 + min * 60 -
           STATION_UTC_OFFSET_S;
}

// The Hanoi reply, fetched at local 2026-12-02 00:15.
static station_weather_cache_t hanoi_cache(void)
{
    station_weather_cache_t c = {.valid = true, .fetched_utc = L(2026, 12, 2, 0, 15)};
    CHECK(station_forecast_parse(hanoi, hanoi_len, &c.forecast));
    return c;
}

static void test_build_none(void)
{
    const station_weather_cache_t c = {.valid = false};
    station_weather_t w;
    station_weather_build(&c, L(2026, 12, 2, 9, 0), false, "Hanoi", &w);
    CHECK_EQ_INT(w.mode, STATION_WEATHER_NONE);
}

static void test_build_current(void)
{
    const station_weather_cache_t c = hanoi_cache();
    station_weather_t w;
    station_weather_build(&c, L(2026, 12, 2, 0, 20), false, "Hanoi", &w);
    CHECK_EQ_INT(w.mode, STATION_WEATHER_CURRENT);
    CHECK_EQ_INT(w.temp_c, 22);
    CHECK_EQ_INT(w.sky, STATION_SKY_DRIZZLE);
    CHECK_EQ_INT(w.high_c, 28);
    CHECK_EQ_INT(w.low_c, 22);
    CHECK_EQ_INT(w.rain_pct, 76);
    CHECK(!w.stale);
    CHECK_STR(w.place, "Hanoi");
}

static void test_build_stale(void)
{
    const station_weather_cache_t c = hanoi_cache();
    station_weather_t w;
    station_weather_build(&c, L(2026, 12, 2, 2, 16), false, "Hanoi", &w);
    CHECK(w.stale);
    CHECK(same_date(w.fetched_date, 2026, 12, 2));
    CHECK_EQ_INT(w.fetched_hour, 0);
    CHECK_EQ_INT(w.fetched_minute, 15);
    station_weather_build(&c, L(2026, 12, 2, 2, 15), false, "Hanoi", &w);
    CHECK(!w.stale);
    // Fetched "in the future": the clock went back, so the age is unknown.
    station_weather_build(&c, L(2026, 12, 2, 0, 14), false, "Hanoi", &w);
    CHECK(w.stale);
}

static void test_build_evening(void)
{
    const station_weather_cache_t c = hanoi_cache();
    station_weather_t w;
    station_weather_build(&c, L(2026, 12, 2, 23, 0), true, "Hanoi", &w);
    CHECK_EQ_INT(w.mode, STATION_WEATHER_TOMORROW);
    CHECK_EQ_INT(w.high_c, 28);
    CHECK_EQ_INT(w.low_c, 22);
    CHECK_EQ_INT(w.rain_pct, 47);
}

static void test_build_yesterday(void)
{
    const station_weather_cache_t c = hanoi_cache();
    station_weather_t w;
    station_weather_build(&c, L(2026, 12, 3, 9, 0), false, "Hanoi", &w);
    CHECK_EQ_INT(w.mode, STATION_WEATHER_CURRENT);
    CHECK_EQ_INT(w.high_c, 28);
    CHECK_EQ_INT(w.low_c, 22);
    CHECK_EQ_INT(w.rain_pct, 47);
    CHECK(w.stale);
    CHECK(same_date(w.fetched_date, 2026, 12, 2));
}

static void test_build_too_old(void)
{
    const station_weather_cache_t c = hanoi_cache();
    station_weather_t w;
    station_weather_build(&c, L(2026, 12, 4, 9, 0), false, "Hanoi", &w);
    CHECK_EQ_INT(w.mode, STATION_WEATHER_NONE);
    station_weather_build(&c, L(2026, 12, 3, 23, 0), true, "Hanoi", &w);
    CHECK_EQ_INT(w.mode, STATION_WEATHER_NONE);
}

int main(void)
{
    hanoi_len = read_fixture("fixtures/open_meteo_hanoi.json", hanoi, sizeof(hanoi));
    test_url();
    test_wmo();
    test_parse_hanoi();
    test_parse_rounding_and_null();
    test_parse_rejects();
    test_build_none();
    test_build_current();
    test_build_stale();
    test_build_evening();
    test_build_yesterday();
    test_build_too_old();
    if (check_failures != 0) {
        fprintf(stderr, "test_station_forecast: %d check(s) failed\n", check_failures);
        return 1;
    }
    printf("test_station_forecast: all checks passed\n");
    return 0;
}
