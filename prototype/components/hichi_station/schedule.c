#include "station_schedule.h"

enum { DAY_S = 86400, HOUR_S = 3600 };

static int64_t floor_div(int64_t a, int64_t b)
{
    const int64_t q = a / b;
    return (a % b != 0 && (a < 0) != (b < 0)) ? q - 1 : q;
}

station_local_t station_local_from_utc(int64_t utc_s)
{
    const int64_t local = utc_s + STATION_UTC_OFFSET_S;
    const int64_t days = floor_div(local, DAY_S);
    const int64_t secs = local - days * DAY_S;
    station_local_t t;
    t.date = station_civil_from_days((int32_t)days);
    t.hour = (uint8_t)(secs / HOUR_S);
    t.minute = (uint8_t)(secs % HOUR_S / 60);
    t.second = (uint8_t)(secs % 60);
    return t;
}

bool station_clock_valid(int64_t utc_s)
{
    return utc_s >= STATION_CLOCK_VALID_FROM;
}

static station_hours_t usable_hours(station_hours_t hours)
{
    return hours.start_hour >= hours.end_hour || hours.end_hour > 23 ? (station_hours_t){6, 23}
                                                                     : hours;
}

station_next_t station_next_wake(int64_t now_utc, station_hours_t hours)
{
    hours = usable_hours(hours);
    const int64_t now_local = now_utc + STATION_UTC_OFFSET_S;
    int64_t wake = (floor_div(now_local + STATION_WAKE_GUARD_S, HOUR_S) + 1) * HOUR_S;
    const int64_t day_start = floor_div(wake, DAY_S) * DAY_S;
    const int64_t hour = (wake - day_start) / HOUR_S;
    if (hour < hours.start_hour) {
        wake = day_start + hours.start_hour * HOUR_S;
    } else if (hour > hours.end_hour) {
        wake = day_start + DAY_S + hours.start_hour * HOUR_S;
    }
    return (station_next_t){
        .wake_utc = wake - STATION_UTC_OFFSET_S,
        .last_of_day = floor_div(wake, DAY_S) != floor_div(now_local, DAY_S),
    };
}

int station_early_wake_wait_s(int64_t now_utc, station_hours_t hours)
{
    hours = usable_hours(hours);
    const int64_t now_local = now_utc + STATION_UTC_OFFSET_S;
    const int64_t next_hour = (floor_div(now_local, HOUR_S) + 1) * HOUR_S;
    const int64_t hour = (next_hour - floor_div(next_hour, DAY_S) * DAY_S) / HOUR_S;
    const int64_t wait = next_hour - now_local;
    return wait <= STATION_WAKE_GUARD_S && hour >= hours.start_hour && hour <= hours.end_hour
               ? (int)wait
               : 0;
}

bool station_time_sync_due(int64_t now_utc, int64_t last_sync_utc)
{
    if (!station_clock_valid(now_utc) || last_sync_utc == 0) {
        return true;
    }
    return floor_div(last_sync_utc + STATION_UTC_OFFSET_S, DAY_S) <
           floor_div(now_utc + STATION_UTC_OFFSET_S, DAY_S);
}
