// Host tests for the airport report (METAR from aviationweather.gov): request,
// reply parser, weather groups and the merge into the Open-Meteo forecast.
// Run from prototype/host_test (fixtures/ is relative to it).

#include <stdio.h>
#include <string.h>

#include "check.h"
#include "station_forecast.h"
#include "station_metar.h"

int check_failures;

#define CHECK_STR(actual, expected) do { \
    if (strcmp((actual), (expected)) != 0) { \
        fprintf(stderr, "%s:%d: CHECK failed: \"%s\" != \"%s\"\n", __FILE__, __LINE__, \
                (actual), (expected)); \
        ++check_failures; \
    } \
} while (0)

// obsTime of the two fixtures: 2026-12-02 18:00 UTC (01:00 on 12-03 at UTC+7)
// and 2026-12-01 10:30 UTC.
enum { T0 = 1796234400, T1 = 1796121000 };

static char dry[1024], tsra[1024];
static size_t dry_len, tsra_len;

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

static void test_url(void)
{
    char url[128];
    CHECK(station_metar_airport_ok("VVTS"));
    CHECK(station_metar_url("VVTS", url, sizeof(url)));
    CHECK_STR(url, "https://aviationweather.gov/api/data/metar?ids=VVTS&format=json");
    const char *bad[] = {"", "VVT", "VVTSX", "vvts", "VV&S", "VVT1"};
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i) {
        if (station_metar_airport_ok(bad[i]) || station_metar_url(bad[i], url, sizeof(url))) {
            fprintf(stderr, "accepted airport \"%s\"\n", bad[i]);
            ++check_failures;
        }
    }
    char small[32];
    CHECK(!station_metar_url("VVTS", small, sizeof(small)));
}

static void test_sky(void)
{
    const struct { const char *wx; int sky; } cases[] = {  // -1: nothing that counts
        {"-RA", STATION_SKY_RAIN}, {"+TSRA BR", STATION_SKY_THUNDER}, {"-TSRA", STATION_SKY_THUNDER},
        {"VCTS", STATION_SKY_THUNDER}, {"FG VCTS", STATION_SKY_THUNDER}, {"-SHRA", STATION_SKY_RAIN},
        {"SH", STATION_SKY_RAIN}, {"DZ", STATION_SKY_DRIZZLE}, {"-DZRA", STATION_SKY_RAIN},
        {"DZ FG", STATION_SKY_DRIZZLE}, {"FG", STATION_SKY_FOG}, {"VCSH", -1}, {"VCFG", -1},
        {"RERA", -1}, {"RETS", -1}, {"MIFG", -1}, {"BCFG", -1}, {"PRFG", -1}, {"BR", -1}, {"HZ", -1},
        {"", -1}, {"X", -1},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        station_sky_t sky = STATION_SKY_COUNT;
        const bool found = station_metar_sky(cases[i].wx, strlen(cases[i].wx), &sky);
        const int got = found ? (int)sky : -1;
        if (got != cases[i].sky || (!found && sky != STATION_SKY_COUNT)) {
            fprintf(stderr, "sky \"%s\": %d, expected %d\n", cases[i].wx, got, cases[i].sky);
            ++check_failures;
        }
    }
}

static void test_parse(void)
{
    const int64_t nows[] = {T1 + 600, T1 + 5400, T1 - 300};
    for (size_t i = 0; i < sizeof(nows) / sizeof(nows[0]); ++i) {
        station_metar_t m;
        memset(&m, 0, sizeof(m));
        CHECK(station_metar_parse(tsra, tsra_len, "VVTS", nows[i], &m));
        CHECK_EQ_INT(m.observed_utc, T1);
        CHECK_EQ_INT(m.temp_c, 31);
        CHECK(m.has_sky);
        CHECK_EQ_INT(m.sky, STATION_SKY_THUNDER);
    }
}

static void test_parse_dry(void)
{
    station_metar_t m;
    memset(&m, 0xa5, sizeof(m));
    CHECK(station_metar_parse(dry, dry_len, "VVTS", T0 + 600, &m));
    CHECK_EQ_INT(m.observed_utc, T0);
    CHECK_EQ_INT(m.temp_c, 27);
    CHECK(!m.has_sky);

    char buf[1024];
    size_t n = replaced(dry, "\"temp\":27", "\"temp\":26.5", buf, sizeof(buf));
    memset(&m, 0, sizeof(m));
    CHECK(station_metar_parse(buf, n, "VVTS", T0 + 600, &m));
    CHECK_EQ_INT(m.temp_c, 27);

    n = replaced(dry, "\"qcField\":16,", "\"qcField\":16,\"wxString\":null,", buf, sizeof(buf));
    memset(&m, 0xa5, sizeof(m));
    CHECK(station_metar_parse(buf, n, "VVTS", T0 + 600, &m));
    CHECK(!m.has_sky);
}

static void expect_rejected(const char *json, size_t len, const char *airport, int64_t now,
                            const char *what)
{
    station_metar_t m, before;
    memset(&m, 0xa5, sizeof(m));
    memcpy(&before, &m, sizeof(m));
    if (station_metar_parse(json, len, airport, now, &m)) {
        fprintf(stderr, "accepted: %s\n", what);
        ++check_failures;
    }
    CHECK(memcmp(&m, &before, sizeof(m)) == 0);
}

static void test_parse_rejects(void)
{
    expect_rejected(dry, dry_len, "VVTS", T0 + 5401, "91 minutes old");
    expect_rejected(dry, dry_len, "VVTS", T0 - 301, "5 minutes and 1 s ahead");
    expect_rejected(dry, dry_len, "VVNB", T0 + 600, "another airport");
    const int64_t now = T0 + 600;
    expect_rejected("[]", 2, "VVTS", now, "no report");
    expect_rejected("{}", 2, "VVTS", now, "object");
    expect_rejected("", 0, "VVTS", now, "empty body");
    expect_rejected("<html></html>", 13, "VVTS", now, "web page");
    expect_rejected(dry, 100, "VVTS", now, "cut at 100 bytes");
    const struct { const char *from, *to; } edits[] = {
        {"\"temp\":27", "\"temp\":null"},
        {"\"temp\":27", "\"temp\":\"27\""},
        {"\"temp\":27", "\"temp\":200"},
        {"\"temp\":27", "\"tamp\":27"},
        {"\"obsTime\":1796234400", "\"obsTime\":\"x\""},
        {"\"obsTime\":1796234400", "\"obstime\":1796234400"},
    };
    for (size_t i = 0; i < sizeof(edits) / sizeof(edits[0]); ++i) {
        char buf[1024];
        const size_t n = replaced(dry, edits[i].from, edits[i].to, buf, sizeof(buf));
        expect_rejected(buf, n, "VVTS", now, edits[i].to);
    }
}

// ---- merging ----

static station_forecast_t forecast_on(int day0, int day1)
{
    station_forecast_t f = {
        .day = {{2026, 12, (uint8_t)day0}, {2026, 12, (uint8_t)day1}},
        .high_c = {34, 33},
        .low_c = {25, 24},
        .rain_pct = {40, 60},
        .sky = {STATION_SKY_RAIN, STATION_SKY_CLOUDY},
        .temp_c = 26,
        .sky_now = STATION_SKY_CLEAR,
    };
    return f;
}

static station_metar_t report(int temp_c)
{
    return (station_metar_t){.observed_utc = T0, .temp_c = (int8_t)temp_c};
}

static void check_forecast_kept(const station_forecast_t *f)
{
    CHECK_EQ_INT(f->sky[0], STATION_SKY_RAIN);
    CHECK_EQ_INT(f->sky[1], STATION_SKY_CLOUDY);
    CHECK_EQ_INT(f->rain_pct[0], 40);
    CHECK_EQ_INT(f->rain_pct[1], 60);
}

static void test_apply_sky(void)
{
    station_forecast_t f = forecast_on(3, 4);
    station_metar_t m = report(27);
    m.has_sky = true;
    m.sky = STATION_SKY_RAIN;
    station_metar_apply(&m, T0 + 600, &f);
    CHECK_EQ_INT(f.temp_c, 27);
    CHECK_EQ_INT(f.sky_now, STATION_SKY_RAIN);
    check_forecast_kept(&f);

    const struct { station_sky_t before, after; } dry_cases[] = {
        {STATION_SKY_CLEAR, STATION_SKY_CLEAR},
        {STATION_SKY_PARTLY_CLOUDY, STATION_SKY_PARTLY_CLOUDY},
        {STATION_SKY_CLOUDY, STATION_SKY_CLOUDY},
        {STATION_SKY_DRIZZLE, STATION_SKY_CLOUDY},
        {STATION_SKY_RAIN, STATION_SKY_CLOUDY},
        {STATION_SKY_FOG, STATION_SKY_CLOUDY},
        {STATION_SKY_THUNDER, STATION_SKY_CLOUDY},
    };
    for (size_t i = 0; i < sizeof(dry_cases) / sizeof(dry_cases[0]); ++i) {
        f = forecast_on(3, 4);
        f.sky_now = dry_cases[i].before;
        m = report(27);
        station_metar_apply(&m, T0 + 600, &f);
        CHECK_EQ_INT(f.temp_c, 27);
        if (f.sky_now != dry_cases[i].after) {
            fprintf(stderr, "dry report on sky %d gave %d, expected %d\n", dry_cases[i].before,
                    f.sky_now, dry_cases[i].after);
            ++check_failures;
        }
        check_forecast_kept(&f);
    }
}

static void check_high_low(const station_forecast_t *f, int h0, int l0, int h1, int l1, int line)
{
    if (f->high_c[0] != h0 || f->low_c[0] != l0 || f->high_c[1] != h1 || f->low_c[1] != l1) {
        fprintf(stderr, "%s:%d: high/low %d/%d %d/%d, expected %d/%d %d/%d\n", __FILE__, line,
                f->high_c[0], f->low_c[0], f->high_c[1], f->low_c[1], h0, l0, h1, l1);
        ++check_failures;
    }
}

static void test_apply_widens_today(void)
{
    // T0 + 600 is 01:10 local on 2026-12-03.
    station_forecast_t f = forecast_on(3, 4);
    station_metar_t m = report(36);
    station_metar_apply(&m, T0 + 600, &f);
    check_high_low(&f, 36, 25, 33, 24, __LINE__);

    f = forecast_on(3, 4);
    m = report(23);
    station_metar_apply(&m, T0 + 600, &f);
    check_high_low(&f, 34, 23, 33, 24, __LINE__);

    f = forecast_on(3, 4);
    m = report(30);
    station_metar_apply(&m, T0 + 600, &f);
    check_high_low(&f, 34, 25, 33, 24, __LINE__);

    f = forecast_on(2, 3);
    m = report(36);
    station_metar_apply(&m, T0 + 600, &f);
    check_high_low(&f, 34, 25, 36, 24, __LINE__);

    f = forecast_on(4, 5);
    m = report(36);
    station_metar_apply(&m, T0 + 600, &f);
    check_high_low(&f, 34, 25, 33, 24, __LINE__);
    CHECK_EQ_INT(f.temp_c, 36);
}

int main(void)
{
    dry_len = read_fixture("fixtures/metar_vvts.json", dry, sizeof(dry));
    tsra_len = read_fixture("fixtures/metar_vvts_tsra.json", tsra, sizeof(tsra));
    test_url();
    test_sky();
    test_parse();
    test_parse_dry();
    test_parse_rejects();
    test_apply_sky();
    test_apply_widens_today();
    if (check_failures != 0) {
        fprintf(stderr, "test_station_metar: %d check(s) failed\n", check_failures);
        return 1;
    }
    printf("test_station_metar: all checks passed\n");
    return 0;
}
