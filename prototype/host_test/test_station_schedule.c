// Host tests for hichi_station UTC+7 time and the hourly wake schedule.

#include <stdio.h>

#include "check.h"
#include "station_schedule.h"

int check_failures;

static const station_hours_t H = {6, 23};

// UTC seconds of a UTC+7 local time.
static int64_t L(int y, int m, int d, int h, int min)
{
    const station_date_t date = {(int16_t)y, (uint8_t)m, (uint8_t)d};
    return (int64_t)station_days_from_civil(date) * 86400 + h * 3600 + min * 60 -
           STATION_UTC_OFFSET_S;
}

static void expect_local(int64_t utc, int y, int m, int d, int h, int min, int s)
{
    const station_local_t t = station_local_from_utc(utc);
    CHECK_EQ_INT(t.date.year, y);
    CHECK_EQ_INT(t.date.month, m);
    CHECK_EQ_INT(t.date.day, d);
    CHECK_EQ_INT(t.hour, h);
    CHECK_EQ_INT(t.minute, min);
    CHECK_EQ_INT(t.second, s);
}

static void expect_wake(int64_t now, station_hours_t hours, int64_t wake, bool last)
{
    const station_next_t n = station_next_wake(now, hours);
    CHECK_EQ_INT(n.wake_utc, wake);
    CHECK_EQ_INT(n.last_of_day, last);
}

static void test_local_from_utc(void)
{
    expect_local(L(2026, 12, 1, 14, 0), 2026, 12, 1, 14, 0, 0);
    expect_local(L(2026, 12, 31, 23, 59) + 60, 2027, 1, 1, 0, 0, 0);
    expect_local(1767225600, 2026, 1, 1, 7, 0, 0);
}

static void test_clock_valid(void)
{
    CHECK(!station_clock_valid(1767225599));
    CHECK(station_clock_valid(1767225600));
    CHECK(!station_clock_valid(0));
}

static void test_next_wake(void)
{
    expect_wake(L(2026, 12, 1, 14, 0), H, L(2026, 12, 1, 15, 0), false);
    expect_wake(L(2026, 12, 1, 22, 0), H, L(2026, 12, 1, 23, 0), false);
    expect_wake(L(2026, 12, 1, 23, 0), H, L(2026, 12, 2, 6, 0), true);
    expect_wake(L(2026, 12, 1, 2, 0), H, L(2026, 12, 1, 6, 0), false);
    expect_wake(L(2026, 12, 31, 23, 0), H, L(2027, 1, 1, 6, 0), true);
}

static void test_next_wake_guard(void)
{
    expect_wake(L(2026, 12, 1, 13, 59) + 50, H, L(2026, 12, 1, 15, 0), false);
    expect_wake(L(2026, 12, 1, 14, 4), H, L(2026, 12, 1, 15, 0), false);
    expect_wake(L(2026, 12, 1, 14, 56), H, L(2026, 12, 1, 16, 0), false);
    expect_wake(L(2026, 12, 1, 22, 58), H, L(2026, 12, 2, 6, 0), true);
    expect_wake(L(2026, 12, 1, 5, 59) + 50, H, L(2026, 12, 1, 7, 0), false);
}

static void test_next_wake_hours(void)
{
    const station_hours_t reversed = {23, 6}, too_late = {6, 24}, all_day = {0, 23};
    expect_wake(L(2026, 12, 1, 23, 0), reversed, L(2026, 12, 2, 6, 0), true);
    expect_wake(L(2026, 12, 1, 14, 0), reversed, L(2026, 12, 1, 15, 0), false);
    expect_wake(L(2026, 12, 1, 23, 0), too_late, L(2026, 12, 2, 6, 0), true);
    expect_wake(L(2026, 12, 1, 23, 0), all_day, L(2026, 12, 2, 0, 0), true);
}

// A timer wake a little before the hour waits for it, so the screen shows the hour.
static void test_early_wake_wait(void)
{
    static const station_hours_t all_day = {0, 23}, reversed = {23, 6};
    CHECK_EQ_INT(station_early_wake_wait_s(L(2026, 12, 1, 14, 59) + 50, H), 10);
    CHECK_EQ_INT(station_early_wake_wait_s(L(2026, 12, 1, 14, 55), H), 300);
    CHECK_EQ_INT(station_early_wake_wait_s(L(2026, 12, 1, 14, 55) - 1, H), 0);
    CHECK_EQ_INT(station_early_wake_wait_s(L(2026, 12, 1, 15, 0), H), 0);
    CHECK_EQ_INT(station_early_wake_wait_s(L(2026, 12, 1, 15, 0) + 12, H), 0);
    CHECK_EQ_INT(station_early_wake_wait_s(L(2026, 12, 1, 5, 58), H), 120);
    CHECK_EQ_INT(station_early_wake_wait_s(L(2026, 12, 1, 22, 59) + 50, H), 10);
    CHECK_EQ_INT(station_early_wake_wait_s(L(2026, 12, 1, 23, 59) + 50, H), 0);
    CHECK_EQ_INT(station_early_wake_wait_s(L(2026, 12, 1, 23, 59) + 50, all_day), 10);
    CHECK_EQ_INT(station_early_wake_wait_s(L(2026, 12, 1, 23, 59) + 50, reversed), 0);
    CHECK_EQ_INT(station_early_wake_wait_s(L(2026, 12, 1, 14, 59) + 50, reversed), 10);
}

static void test_sync_due(void)
{
    const int64_t synced = L(2026, 12, 1, 6, 0);
    CHECK(station_time_sync_due(0, synced));
    CHECK(station_time_sync_due(L(2026, 12, 1, 14, 0), 0));
    CHECK(station_time_sync_due(L(2026, 12, 2, 6, 0), synced));
    CHECK(!station_time_sync_due(L(2026, 12, 1, 14, 0), synced));
}

int main(void)
{
    test_local_from_utc();
    test_clock_valid();
    test_next_wake();
    test_next_wake_guard();
    test_next_wake_hours();
    test_early_wake_wait();
    test_sync_due();
    if (check_failures != 0) {
        fprintf(stderr, "test_station_schedule: %d check(s) failed\n", check_failures);
        return 1;
    }
    printf("test_station_schedule: all checks passed\n");
    return 0;
}
