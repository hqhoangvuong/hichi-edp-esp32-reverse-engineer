#include "station_clock.h"

#include "station_schedule.h"

station_clock_t station_clock_decide(station_rtc_status_t rtc, int64_t rtc_utc, int64_t system_utc,
                                     int64_t last_sync_utc)
{
    station_clock_t c = {STATION_CLOCK_UNKNOWN, 0, true};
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
