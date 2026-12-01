#include "station_date.h"

bool station_is_leap_year(int year)
{
    return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
}

int station_days_in_month(int year, int month)
{
    static const uint8_t days[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month < 1 || month > 12) {
        return 0;
    }
    return month == 2 && station_is_leap_year(year) ? 29 : days[month - 1];
}

// Day numbers via 400-year eras whose years start on 1 March, so the leap day
// is the last day of a year (method described by Howard Hinnant).
int32_t station_days_from_civil(station_date_t d)
{
    const int32_t y = d.year - (d.month <= 2 ? 1 : 0);
    const int32_t era = (y >= 0 ? y : y - 399) / 400;
    const int32_t yoe = y - era * 400;                                   // 0..399
    const int32_t mp = (d.month + 9) % 12;                               // March = 0
    const int32_t doy = (153 * mp + 2) / 5 + d.day - 1;                  // 0..365
    const int32_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;           // 0..146096
    return era * 146097 + doe - 719468;
}

station_date_t station_civil_from_days(int32_t days)
{
    const int32_t z = days + 719468;
    const int32_t era = (z >= 0 ? z : z - 146096) / 146097;
    const int32_t doe = z - era * 146097;
    const int32_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int32_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const int32_t mp = (5 * doy + 2) / 153;
    const int32_t day = doy - (153 * mp + 2) / 5 + 1;
    const int32_t month = mp < 10 ? mp + 3 : mp - 9;
    const int32_t year = yoe + era * 400 + (month <= 2 ? 1 : 0);
    return (station_date_t){(int16_t)year, (uint8_t)month, (uint8_t)day};
}

station_date_t station_add_days(station_date_t d, int32_t n)
{
    return station_civil_from_days(station_days_from_civil(d) + n);
}

bool station_date_equal(station_date_t a, station_date_t b)
{
    return a.year == b.year && a.month == b.month && a.day == b.day;
}

int station_weekday(station_date_t d)
{
    // 1970-01-01 was a Thursday (3 with Monday = 0).
    const int32_t w = (station_days_from_civil(d) + 3) % 7;
    return (int)(w < 0 ? w + 7 : w);
}

int station_iso_week(station_date_t d)
{
    // The ISO week belongs to the year that contains its Thursday.
    const int32_t days = station_days_from_civil(d);
    const station_date_t thursday = station_civil_from_days(days - station_weekday(d) + 3);
    const station_date_t jan1 = {thursday.year, 1, 1};
    return (int)((station_days_from_civil(thursday) - station_days_from_civil(jan1)) / 7 + 1);
}
