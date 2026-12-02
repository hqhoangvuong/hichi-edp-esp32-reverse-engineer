// Host tests for choosing the station's clock (DS3231, system or unknown).

#include <stdio.h>

#include "check.h"
#include "station_clock.h"

int check_failures;

static const int64_t NOW = 1796214645;                // 2026-12-02 19:30:45 local
static const int64_t SYNC_TODAY = 1796214645 - 3600;  // same local day
static const int64_t SYNC_YESTERDAY = 1796214645 - 86400;
static const int64_t YEAR_2000 = 946684800;

static void expect(station_clock_t c, station_clock_source_t source, int64_t utc_s, bool sync_now)
{
    CHECK_EQ_INT(c.source, source);
    CHECK_EQ_INT(c.utc_s, utc_s);
    CHECK_EQ_INT(c.sync_now, sync_now);
}

static void test_decide_rtc_ok(void)
{
    // After a reset with no system clock the DS3231 alone gives the date.
    expect(station_clock_decide(STATION_RTC_OK, NOW, 0, 0), STATION_CLOCK_RTC, NOW, true);
    expect(station_clock_decide(STATION_RTC_OK, NOW, NOW - 500, SYNC_TODAY), STATION_CLOCK_RTC, NOW,
           false);
    expect(station_clock_decide(STATION_RTC_OK, NOW, NOW - 500, SYNC_YESTERDAY), STATION_CLOCK_RTC,
           NOW, true);
}

static void test_decide_absent(void)
{
    expect(station_clock_decide(STATION_RTC_ABSENT, 0, NOW, SYNC_TODAY), STATION_CLOCK_SYSTEM, NOW,
           false);
    expect(station_clock_decide(STATION_RTC_ABSENT, 0, NOW, SYNC_YESTERDAY), STATION_CLOCK_SYSTEM,
           NOW, true);
    expect(station_clock_decide(STATION_RTC_ABSENT, 0, 0, 0), STATION_CLOCK_UNKNOWN, 0, true);
}

static void test_decide_stopped(void)
{
    const station_rtc_status_t lost[] = {STATION_RTC_STOPPED, STATION_RTC_INVALID};
    for (int i = 0; i < 2; ++i) {
        expect(station_clock_decide(lost[i], YEAR_2000, NOW, SYNC_TODAY), STATION_CLOCK_SYSTEM, NOW,
               true);
        expect(station_clock_decide(lost[i], YEAR_2000, 0, 0), STATION_CLOCK_UNKNOWN, 0, true);
    }
}

int main(void)
{
    test_decide_rtc_ok();
    test_decide_absent();
    test_decide_stopped();
    if (check_failures != 0) {
        fprintf(stderr, "test_station_clock: %d check(s) failed\n", check_failures);
        return 1;
    }
    printf("test_station_clock: all checks passed\n");
    return 0;
}
