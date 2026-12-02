// Host tests for choosing the station's clock (DS3231, system or unknown).

#include <stdio.h>

#include "check.h"
#include "station_clock.h"

int check_failures;

static const int64_t NOW = 1796214645;                // 2026-12-02 19:30:45 local
static const int64_t SYNC_TODAY = 1796214645 - 3600;  // same local day
static const int64_t SYNC_YESTERDAY = 1796214645 - 86400;
static const int64_t YEAR_2000 = 946684800;
static const int64_t JUST_BOOTED = 4;

// No doubt about the DS3231 from an earlier failed write.
static station_clock_t decide(station_rtc_status_t rtc, int64_t rtc_utc, int64_t system_utc,
                              int64_t last_sync_utc)
{
    return station_clock_decide(rtc, rtc_utc, false, system_utc, last_sync_utc);
}

static void expect(station_clock_t c, station_clock_source_t source, int64_t utc_s, bool sync_now)
{
    CHECK_EQ_INT(c.source, source);
    CHECK_EQ_INT(c.utc_s, utc_s);
    CHECK_EQ_INT(c.sync_now, sync_now);
}

static void test_decide_rtc_ok(void)
{
    // After a reset with no system clock the DS3231 alone gives the date.
    expect(decide(STATION_RTC_OK, NOW, 0, 0), STATION_CLOCK_RTC, NOW, true);
    expect(decide(STATION_RTC_OK, NOW, JUST_BOOTED, 0), STATION_CLOCK_RTC, NOW, true);
    expect(decide(STATION_RTC_OK, NOW, NOW - 500, SYNC_TODAY), STATION_CLOCK_RTC, NOW, false);
    expect(decide(STATION_RTC_OK, NOW, NOW - 500, SYNC_YESTERDAY), STATION_CLOCK_RTC, NOW, true);
}

static void test_decide_absent(void)
{
    expect(decide(STATION_RTC_ABSENT, 0, NOW, SYNC_TODAY), STATION_CLOCK_SYSTEM, NOW, false);
    expect(decide(STATION_RTC_ABSENT, 0, NOW, SYNC_YESTERDAY), STATION_CLOCK_SYSTEM, NOW, true);
    expect(decide(STATION_RTC_ABSENT, 0, 0, 0), STATION_CLOCK_UNKNOWN, 0, true);
    expect(decide(STATION_RTC_ABSENT, 0, JUST_BOOTED, 0), STATION_CLOCK_UNKNOWN, 0, true);
}

static void test_decide_stopped(void)
{
    const station_rtc_status_t lost[] = {STATION_RTC_STOPPED, STATION_RTC_INVALID};
    for (int i = 0; i < 2; ++i) {
        expect(decide(lost[i], YEAR_2000, NOW, SYNC_TODAY), STATION_CLOCK_SYSTEM, NOW, true);
        expect(decide(lost[i], YEAR_2000, 0, 0), STATION_CLOCK_UNKNOWN, 0, true);
    }
}

// A DS3231 whose last write failed reads OK but must not be believed.
static void test_decide_suspect(void)
{
    expect(station_clock_decide(STATION_RTC_OK, NOW - 200, true, NOW, SYNC_TODAY),
           STATION_CLOCK_SYSTEM, NOW, true);
    expect(station_clock_decide(STATION_RTC_OK, NOW, true, JUST_BOOTED, 0), STATION_CLOCK_UNKNOWN, 0,
           true);
}

// A time before the last internet sync is provably wrong.
static void test_decide_before_last_sync(void)
{
    expect(decide(STATION_RTC_OK, NOW - 300 * 86400, NOW, SYNC_TODAY), STATION_CLOCK_SYSTEM, NOW,
           true);
    expect(decide(STATION_RTC_OK, SYNC_TODAY - 3, NOW, SYNC_TODAY), STATION_CLOCK_SYSTEM, NOW, true);
    // Whole-second setting and reading may lag the sync a little.
    expect(decide(STATION_RTC_OK, SYNC_TODAY - 2, SYNC_TODAY, SYNC_TODAY), STATION_CLOCK_RTC,
           SYNC_TODAY - 2, false);
}

static void test_advance_ok(void)
{
    CHECK(station_clock_advance_ok(NOW, NOW + 100, 100));
    CHECK(station_clock_advance_ok(NOW, NOW + 102, 100));
    CHECK(station_clock_advance_ok(NOW, NOW + 98, 100));
    CHECK(!station_clock_advance_ok(NOW, NOW + 103, 100));
    CHECK(!station_clock_advance_ok(NOW, NOW + 97, 100));
    CHECK(!station_clock_advance_ok(NOW, NOW - 300 * 86400, 100));
}

int main(void)
{
    test_decide_rtc_ok();
    test_decide_absent();
    test_decide_stopped();
    test_decide_suspect();
    test_decide_before_last_sync();
    test_advance_ok();
    if (check_failures != 0) {
        fprintf(stderr, "test_station_clock: %d check(s) failed\n", check_failures);
        return 1;
    }
    printf("test_station_clock: all checks passed\n");
    return 0;
}
