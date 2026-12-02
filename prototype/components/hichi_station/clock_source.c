#include "station_clock.h"

#include "station_schedule.h"

// Whole-second setting and reading can differ this much from the true time.
enum { TOLERANCE_S = 2 };

station_clock_t station_clock_decide(station_rtc_status_t rtc, int64_t rtc_utc, bool rtc_suspect,
                                     int64_t system_utc, int64_t last_sync_utc)
{
    station_clock_t c = {STATION_CLOCK_UNKNOWN, 0, true};
    if (rtc == STATION_RTC_OK && (rtc_suspect || rtc_utc < last_sync_utc - TOLERANCE_S)) {
        rtc = STATION_RTC_INVALID;
    }
    if (rtc == STATION_RTC_OK) {
        c.source = STATION_CLOCK_RTC;
        c.utc_s = rtc_utc;
    } else if (station_clock_valid(system_utc)) {
        c.source = STATION_CLOCK_SYSTEM;
        c.utc_s = system_utc;
    } else {
        return c;
    }
    const bool lost = rtc == STATION_RTC_STOPPED || rtc == STATION_RTC_INVALID;
    c.sync_now = lost || station_time_sync_due(c.utc_s, last_sync_utc);
    return c;
}

bool station_clock_advance_ok(int64_t before_utc, int64_t after_utc, int64_t elapsed_s)
{
    const int64_t error = after_utc - before_utc - elapsed_s;
    return error >= -TOLERANCE_S && error <= TOLERANCE_S;
}
