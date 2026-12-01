// Host tests for hichi_station date math (Gregorian, Monday-first, ISO weeks).

#include <stdio.h>

#include "check.h"
#include "station_date.h"

int check_failures;

static station_date_t D(int y, int m, int d)
{
    return (station_date_t){(int16_t)y, (uint8_t)m, (uint8_t)d};
}

static void test_leap_and_lengths(void)
{
    CHECK(station_is_leap_year(2000));
    CHECK(station_is_leap_year(2028));
    CHECK(!station_is_leap_year(2026));
    CHECK(!station_is_leap_year(2100));
    CHECK_EQ_INT(station_days_in_month(2026, 2), 28);
    CHECK_EQ_INT(station_days_in_month(2028, 2), 29);
    CHECK_EQ_INT(station_days_in_month(2026, 4), 30);
    CHECK_EQ_INT(station_days_in_month(2026, 12), 31);
}

static void test_day_numbers(void)
{
    CHECK_EQ_INT(station_days_from_civil(D(1970, 1, 1)), 0);
    CHECK_EQ_INT(station_days_from_civil(D(2026, 12, 1)), 20788);
    const int32_t first = station_days_from_civil(D(2000, 1, 1));
    const int32_t last = station_days_from_civil(D(2099, 12, 31));
    for (int32_t n = first; n <= last; ++n) {
        CHECK_EQ_INT(station_days_from_civil(station_civil_from_days(n)), n);
    }
    CHECK(station_date_equal(station_add_days(D(2026, 12, 31), 1), D(2027, 1, 1)));
    CHECK(station_date_equal(station_add_days(D(2028, 3, 1), -1), D(2028, 2, 29)));
    CHECK(!station_date_equal(D(2026, 12, 1), D(2026, 12, 2)));
}

static void test_weekday_and_week(void)
{
    CHECK_EQ_INT(station_weekday(D(2026, 12, 1)), 1);  // Tuesday
    CHECK_EQ_INT(station_weekday(D(2000, 1, 1)), 5);   // Saturday
    CHECK_EQ_INT(station_weekday(D(2026, 3, 1)), 6);   // Sunday
    CHECK_EQ_INT(station_iso_week(D(2026, 12, 1)), 49);
    CHECK_EQ_INT(station_iso_week(D(2026, 1, 1)), 1);
    CHECK_EQ_INT(station_iso_week(D(2027, 1, 1)), 53);
    CHECK_EQ_INT(station_iso_week(D(2021, 1, 3)), 53);
    CHECK_EQ_INT(station_iso_week(D(2024, 12, 30)), 1);
}

int main(void)
{
    test_leap_and_lengths();
    test_day_numbers();
    test_weekday_and_week();
    if (check_failures != 0) {
        fprintf(stderr, "test_station_date: %d check(s) failed\n", check_failures);
        return 1;
    }
    printf("test_station_date: all checks passed\n");
    return 0;
}
