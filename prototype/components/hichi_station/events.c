#include <stdio.h>
#include <string.h>

#include "station_events.h"

static bool birthday_on(const station_birthday_t *b, station_date_t d)
{
    if (b->month == d.month && b->day == d.day) {
        return true;
    }
    // 29 February birthdays are marked on 28 February in non-leap years.
    return b->month == 2 && b->day == 29 && d.month == 2 && d.day == 28 &&
           !station_is_leap_year(d.year);
}

static void copy_text(char *out, size_t size, const char *text)
{
    snprintf(out, size, "%s", text);
}

void station_month_marks(int year, int month, uint32_t mask, const station_birthday_t *birthdays,
                         size_t count, station_day_mark_t marks[32])
{
    memset(marks, 0, 32 * sizeof(marks[0]));
    const int days = station_days_in_month(year, month);
    for (int day = 1; day <= days; ++day) {
        const station_date_t d = {(int16_t)year, (uint8_t)month, (uint8_t)day};
        station_day_mark_t *m = &marks[day];
        station_holiday_t holidays[STATION_HOLIDAY_COUNT];
        const int n = station_holidays_on(d, mask, holidays, STATION_HOLIDAY_COUNT);
        if (n > 0) {
            m->holiday = true;
            copy_text(m->label, sizeof(m->label), station_holiday_short_name(holidays[0]));
        }
        int total = n;
        for (size_t i = 0; i < count; ++i) {
            if (birthday_on(&birthdays[i], d)) {
                if (total == 0) {
                    copy_text(m->label, sizeof(m->label), birthdays[i].name);
                }
                m->birthday = true;
                ++total;
            }
        }
        m->count = (uint8_t)(total > 255 ? 255 : total);
    }
}

bool station_next_event(station_date_t today, uint32_t mask, const station_birthday_t *birthdays,
                        size_t count, station_next_event_t *out)
{
    for (int i = 0; i <= 366; ++i) {
        const station_date_t d = station_add_days(today, i);
        station_holiday_t h;
        if (station_holidays_on(d, mask, &h, 1) == 1) {
            *out = (station_next_event_t){.date = d, .days_away = i, .holiday = true};
            copy_text(out->text, sizeof(out->text), station_holiday_full_name(h));
            return true;
        }
        for (size_t b = 0; b < count; ++b) {
            if (birthday_on(&birthdays[b], d)) {
                *out = (station_next_event_t){.date = d, .days_away = i, .holiday = false};
                snprintf(out->text, sizeof(out->text), "%s's birthday", birthdays[b].name);
                return true;
            }
        }
    }
    return false;
}
