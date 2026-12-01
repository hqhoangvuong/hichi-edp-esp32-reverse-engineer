// Host tests for hichi_station holidays, birthdays and the next event.

#include <stdio.h>
#include <string.h>

#include "check.h"
#include "station_events.h"

int check_failures;

static station_date_t D(int y, int m, int d)
{
    return (station_date_t){(int16_t)y, (uint8_t)m, (uint8_t)d};
}

// Holidays on a date, compared with an expected list.
static void expect_holidays(station_date_t d, uint32_t mask, const station_holiday_t *expected,
                            int expected_count)
{
    station_holiday_t got[4];
    const int n = station_holidays_on(d, mask, got, 4);
    CHECK_EQ_INT(n, expected_count);
    for (int i = 0; i < n && i < expected_count; ++i) {
        CHECK_EQ_INT(got[i], expected[i]);
    }
}

static void test_holidays_on(void)
{
    const station_holiday_t tet[] = {STATION_HOLIDAY_TET};
    const station_holiday_t hung[] = {STATION_HOLIDAY_HUNG_KINGS};
    const station_holiday_t reunification[] = {STATION_HOLIDAY_REUNIFICATION};
    const station_holiday_t lantern[] = {STATION_HOLIDAY_LANTERN};
    const station_holiday_t christmas[] = {STATION_HOLIDAY_CHRISTMAS};
    expect_holidays(D(2026, 2, 17), STATION_HOLIDAYS_ALL, tet, 1);
    expect_holidays(D(2026, 2, 19), STATION_HOLIDAYS_ALL, tet, 1);
    expect_holidays(D(2026, 2, 20), STATION_HOLIDAYS_ALL, NULL, 0);
    expect_holidays(D(2030, 2, 2), STATION_HOLIDAYS_ALL, tet, 1);
    expect_holidays(D(2026, 4, 26), STATION_HOLIDAYS_ALL, hung, 1);
    expect_holidays(D(2026, 4, 30), STATION_HOLIDAYS_ALL, reunification, 1);
    expect_holidays(D(2026, 3, 3), STATION_HOLIDAYS_ALL, lantern, 1);
    expect_holidays(D(2026, 12, 25), STATION_HOLIDAYS_ALL, christmas, 1);
    expect_holidays(D(2026, 12, 25), STATION_HOLIDAYS_ALL & ~(1u << STATION_HOLIDAY_CHRISTMAS), NULL, 0);
    CHECK(strcmp(station_holiday_short_name(STATION_HOLIDAY_TET), "Tết") == 0);
    CHECK(strcmp(station_holiday_full_name(STATION_HOLIDAY_NEW_YEAR), "New Year's Day") == 0);
}

static void test_lunar_table_range(void)
{
    CHECK(station_lunar_table_covers(2026));
    CHECK(station_lunar_table_covers(2060));
    CHECK(!station_lunar_table_covers(2025));
    CHECK(!station_lunar_table_covers(2061));
    station_holiday_t got[4];
    CHECK_EQ_INT(station_holidays_on(D(2061, 1, 23), STATION_HOLIDAYS_ALL, got, 4), 0);
}

static const station_birthday_t BIRTHDAYS[] = {
    {"Mom", 12, 14, 0},
    {"An", 12, 28, 0},
};

static void test_month_marks(void)
{
    station_day_mark_t marks[32];
    station_month_marks(2026, 12, STATION_HOLIDAYS_ALL, BIRTHDAYS, 2, marks);
    CHECK_EQ_INT(marks[1].count, 0);
    CHECK(marks[14].birthday && !marks[14].holiday);
    CHECK(strcmp(marks[14].label, "Mom") == 0);
    CHECK(marks[22].holiday);
    CHECK(strcmp(marks[22].label, "Army Day") == 0);
    CHECK(marks[25].holiday);
    CHECK(strcmp(marks[25].label, "Christmas") == 0);
    CHECK(marks[28].birthday);
    CHECK(strcmp(marks[28].label, "An") == 0);
}

static void test_shared_day(void)
{
    const station_birthday_t b[] = {{"Mom", 12, 14, 0}, {"An", 12, 28, 0}, {"Bao", 12, 25, 0}};
    station_day_mark_t marks[32];
    station_month_marks(2026, 12, STATION_HOLIDAYS_ALL, b, 3, marks);
    CHECK_EQ_INT(marks[25].count, 2);
    CHECK(marks[25].holiday && marks[25].birthday);
    CHECK(strcmp(marks[25].label, "Christmas") == 0);
}

static void test_leap_day_birthday(void)
{
    const station_birthday_t b[] = {{"Leap", 2, 29, 0}};
    station_day_mark_t marks[32];
    station_month_marks(2027, 2, 0, b, 1, marks);
    CHECK(marks[28].birthday);
    station_month_marks(2028, 2, 0, b, 1, marks);
    CHECK(marks[29].birthday);
    CHECK(!marks[28].birthday);
}

static void test_next_event(void)
{
    station_next_event_t e;
    CHECK(station_next_event(D(2026, 12, 1), STATION_HOLIDAYS_ALL, BIRTHDAYS, 2, &e));
    CHECK(station_date_equal(e.date, D(2026, 12, 14)));
    CHECK_EQ_INT(e.days_away, 13);
    CHECK(strcmp(e.text, "Mom's birthday") == 0);
    CHECK(!e.holiday);
    CHECK(station_next_event(D(2026, 12, 14), STATION_HOLIDAYS_ALL, BIRTHDAYS, 2, &e));
    CHECK_EQ_INT(e.days_away, 0);
    CHECK(!station_next_event(D(2026, 12, 1), 0, NULL, 0, &e));
}

static void test_next_event_year_boundary(void)
{
    station_next_event_t e;
    CHECK(station_next_event(D(2026, 12, 31), STATION_HOLIDAYS_ALL, NULL, 0, &e));
    CHECK(station_date_equal(e.date, D(2027, 1, 1)));
    CHECK_EQ_INT(e.days_away, 1);
    CHECK(strcmp(e.text, "New Year's Day") == 0);
}

static void test_next_event_prefers_holiday(void)
{
    const station_birthday_t b[] = {{"Bao", 12, 22, 0}};
    station_next_event_t e;
    CHECK(station_next_event(D(2026, 12, 20), STATION_HOLIDAYS_ALL, b, 1, &e));
    CHECK(strcmp(e.text, "Army Day") == 0);
    CHECK(e.holiday);
}

int main(void)
{
    test_holidays_on();
    test_lunar_table_range();
    test_month_marks();
    test_shared_day();
    test_leap_day_birthday();
    test_next_event();
    test_next_event_year_boundary();
    test_next_event_prefers_holiday();
    if (check_failures != 0) {
        fprintf(stderr, "test_station_events: %d check(s) failed\n", check_failures);
        return 1;
    }
    printf("test_station_events: all checks passed\n");
    return 0;
}
