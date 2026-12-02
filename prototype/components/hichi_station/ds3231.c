#include "station_ds3231.h"

#include "station_date.h"

enum {
    REG_SECONDS = 0x00,
    REG_CONTROL = 0x0e,
    REG_STATUS = 0x0f,
    BURST_LEN = 16,          // time, alarms, control and status
    CONTROL_DEFAULT = 0x1c,  // power-on value: EOSC clear (runs from the coin cell)
    STATUS_OSF = 0x80,
    HOURS_12H = 0x40,
    MONTH_CENTURY = 0x80,
    FIRST_YEAR = 2026,  // clock-valid start
    LAST_YEAR = 2060,   // end of the lunar holiday table
    DAY_S = 86400,
    READ_BACK_MAX_S = 2,
    WRITE_ATTEMPTS = 3,
};

const char *station_rtc_status_text(station_rtc_status_t s)
{
    switch (s) {
    case STATION_RTC_OK:
        return "ok";
    case STATION_RTC_ABSENT:
        return "absent";
    case STATION_RTC_STOPPED:
        return "stopped";
    case STATION_RTC_INVALID:
        return "invalid";
    default:
        return "unknown";
    }
}

static uint8_t to_bcd(int v)
{
    return (uint8_t)((v / 10) << 4 | v % 10);
}

// The value, or -1 when a digit is not decimal.
static int from_bcd(uint8_t b)
{
    return (b >> 4) > 9 || (b & 0x0f) > 9 ? -1 : (b >> 4) * 10 + (b & 0x0f);
}

static bool decode(const uint8_t *r, int64_t *utc_s)
{
    if ((r[2] & HOURS_12H) != 0 || (r[5] & MONTH_CENTURY) != 0) {
        return false;
    }
    const int second = from_bcd(r[0]), minute = from_bcd(r[1]), hour = from_bcd(r[2]);
    const int day = from_bcd(r[4]), month = from_bcd(r[5]), yy = from_bcd(r[6]);
    if (second < 0 || second > 59 || minute < 0 || minute > 59 || hour < 0 || hour > 23 || yy < 0) {
        return false;
    }
    const int year = 2000 + yy;
    if (year < FIRST_YEAR || year > LAST_YEAR || day < 1 ||
        day > station_days_in_month(year, month)) {  // 0 for a bad month
        return false;
    }
    const station_date_t date = {(int16_t)year, (uint8_t)month, (uint8_t)day};
    *utc_s = (int64_t)station_days_from_civil(date) * DAY_S + hour * 3600 + minute * 60 + second;
    return true;
}

station_rtc_status_t station_ds3231_read(const station_i2c_t *bus, int64_t *utc_s)
{
    // One burst: the time registers are latched on the START.
    const uint8_t reg = REG_SECONDS;
    uint8_t r[BURST_LEN];
    if (!bus->write_read(bus->ctx, STATION_DS3231_ADDRESS, &reg, 1, r, sizeof(r))) {
        return STATION_RTC_ABSENT;
    }
    if ((r[REG_STATUS] & STATUS_OSF) != 0) {
        return STATION_RTC_STOPPED;
    }
    return decode(r, utc_s) ? STATION_RTC_OK : STATION_RTC_INVALID;
}

static bool write_once(const station_i2c_t *bus, const uint8_t *time, size_t time_len,
                       int64_t utc_s)
{
    static const uint8_t CONTROL[] = {REG_CONTROL, CONTROL_DEFAULT, 0x00};
    if (!bus->write(bus->ctx, STATION_DS3231_ADDRESS, time, time_len) ||
        !bus->write(bus->ctx, STATION_DS3231_ADDRESS, CONTROL, sizeof(CONTROL))) {
        return false;
    }
    int64_t back = 0;
    if (station_ds3231_read(bus, &back) != STATION_RTC_OK) {
        return false;
    }
    const int64_t diff = back - utc_s;
    return diff >= -READ_BACK_MAX_S && diff <= READ_BACK_MAX_S;
}

bool station_ds3231_write(const station_i2c_t *bus, int64_t utc_s)
{
    if (utc_s < 0) {
        return false;
    }
    const station_date_t d = station_civil_from_days((int32_t)(utc_s / DAY_S));
    if (d.year < FIRST_YEAR || d.year > LAST_YEAR) {
        return false;
    }
    const int s = (int)(utc_s % DAY_S);
    const uint8_t time[] = {
        REG_SECONDS,
        to_bcd(s % 60),
        to_bcd(s / 60 % 60),
        to_bcd(s / 3600),
        (uint8_t)(station_weekday(d) + 1),
        to_bcd(d.day),
        to_bcd(d.month),
        to_bcd(d.year - 2000),
    };
    for (int i = 0; i < WRITE_ATTEMPTS; ++i) {
        if (write_once(bus, time, sizeof(time), utc_s)) {
            return true;
        }
    }
    return false;
}
