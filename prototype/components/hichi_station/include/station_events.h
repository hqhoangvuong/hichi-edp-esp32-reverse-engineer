#pragma once

// Vietnamese holidays and birthdays for the station calendar. Plain C.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "station_date.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { STATION_NAME_MAX = 16 };  // bytes including NUL, UTF-8

typedef struct {
    char name[STATION_NAME_MAX];
    uint8_t month;
    uint8_t day;
    uint16_t year;  // 0 = unknown
} station_birthday_t;

// Table order; on a day, holidays are listed in this order.
typedef enum {
    STATION_HOLIDAY_NEW_YEAR,       // 1/1
    STATION_HOLIDAY_TET,            // lunar 1/1 to 3/1
    STATION_HOLIDAY_LANTERN,        // lunar 15/1
    STATION_HOLIDAY_WOMENS_DAY,     // 8/3
    STATION_HOLIDAY_HUNG_KINGS,     // lunar 10/3
    STATION_HOLIDAY_REUNIFICATION,  // 30/4
    STATION_HOLIDAY_LABOUR,         // 1/5
    STATION_HOLIDAY_CHILDREN,       // 1/6
    STATION_HOLIDAY_MID_AUTUMN,     // lunar 15/8
    STATION_HOLIDAY_NATIONAL,       // 2/9
    STATION_HOLIDAY_VN_WOMENS_DAY,  // 20/10
    STATION_HOLIDAY_TEACHERS,       // 20/11
    STATION_HOLIDAY_ARMY,           // 22/12
    STATION_HOLIDAY_CHRISTMAS,      // 25/12
    STATION_HOLIDAY_KITCHEN_GODS,   // lunar 23/12
    STATION_HOLIDAY_COUNT
} station_holiday_t;

#define STATION_HOLIDAYS_ALL ((uint32_t)((1u << STATION_HOLIDAY_COUNT) - 1u))

const char *station_holiday_short_name(station_holiday_t h);  // fits a day cell, e.g. "Tết"
const char *station_holiday_full_name(station_holiday_t h);   // e.g. "Lunar New Year (Tết)"
// Lunar holidays exist only for years in the generated table (2026..2060).
bool station_lunar_table_covers(int year);
// Holidays on d enabled in mask (bit = 1 << station_holiday_t), in table
// order; writes at most max and returns how many were written.
int station_holidays_on(station_date_t d, uint32_t mask, station_holiday_t *out, int max);

typedef struct {
    uint8_t count;   // events on the day
    bool holiday;
    bool birthday;
    char label[STATION_NAME_MAX];  // first event: holiday short name or birthday name
} station_day_mark_t;

// Fills marks[1 .. days in month]; marks[0] and unused entries are zeroed.
// A 29 February birthday shows on 28 February in non-leap years.
void station_month_marks(int year, int month, uint32_t mask, const station_birthday_t *birthdays,
                         size_t count, station_day_mark_t marks[32]);

typedef struct {
    station_date_t date;
    int days_away;  // 0 = today
    bool holiday;
    char text[64];  // holiday full name or "<name>'s birthday"
} station_next_event_t;

// First event from today to today + 366 days (holidays before birthdays on
// the same day). Returns false when there is none.
bool station_next_event(station_date_t today, uint32_t mask, const station_birthday_t *birthdays,
                        size_t count, station_next_event_t *out);

#ifdef __cplusplus
}
#endif
