#include "station_events.h"
#include "station_lunar.h"

typedef enum { SOLAR, LUNAR } holiday_kind_t;

typedef struct {
    holiday_kind_t kind;
    uint8_t month, day;  // solar date (SOLAR only)
    const char *short_name;
    const char *full_name;
} holiday_info_t;

static const holiday_info_t HOLIDAYS[STATION_HOLIDAY_COUNT] = {
    [STATION_HOLIDAY_NEW_YEAR] = {SOLAR, 1, 1, "New Year", "New Year's Day"},
    [STATION_HOLIDAY_TET] = {LUNAR, 0, 0, "Tết", "Lunar New Year (Tết)"},
    [STATION_HOLIDAY_LANTERN] = {LUNAR, 0, 0, "Lantern", "Lantern Festival"},
    [STATION_HOLIDAY_WOMENS_DAY] = {SOLAR, 3, 8, "Women's", "International Women's Day"},
    [STATION_HOLIDAY_HUNG_KINGS] = {LUNAR, 0, 0, "Hùng Kings", "Hùng Kings' Day"},
    [STATION_HOLIDAY_REUNIFICATION] = {SOLAR, 4, 30, "Reunification", "Reunification Day"},
    [STATION_HOLIDAY_LABOUR] = {SOLAR, 5, 1, "Labour", "Labour Day"},
    [STATION_HOLIDAY_CHILDREN] = {SOLAR, 6, 1, "Children", "Children's Day"},
    [STATION_HOLIDAY_MID_AUTUMN] = {LUNAR, 0, 0, "Mid-Autumn", "Mid-Autumn Festival"},
    [STATION_HOLIDAY_NATIONAL] = {SOLAR, 9, 2, "National", "National Day"},
    [STATION_HOLIDAY_VN_WOMENS_DAY] = {SOLAR, 10, 20, "VN Women", "Vietnamese Women's Day"},
    [STATION_HOLIDAY_TEACHERS] = {SOLAR, 11, 20, "Teachers", "Teachers' Day"},
    [STATION_HOLIDAY_ARMY] = {SOLAR, 12, 22, "Army Day", "Army Day"},
    [STATION_HOLIDAY_CHRISTMAS] = {SOLAR, 12, 25, "Christmas", "Christmas"},
    [STATION_HOLIDAY_KITCHEN_GODS] = {LUNAR, 0, 0, "Kitchen Gods", "Kitchen Gods' Day"},
};

const char *station_holiday_short_name(station_holiday_t h)
{
    return (unsigned)h < STATION_HOLIDAY_COUNT ? HOLIDAYS[h].short_name : "";
}

const char *station_holiday_full_name(station_holiday_t h)
{
    return (unsigned)h < STATION_HOLIDAY_COUNT ? HOLIDAYS[h].full_name : "";
}

static const station_lunar_year_t *lunar_year(int year)
{
    for (size_t i = 0; i < station_lunar_year_count; ++i) {
        if (station_lunar_years[i].year == year) {
            return &station_lunar_years[i];
        }
    }
    return NULL;
}

bool station_lunar_table_covers(int year)
{
    return lunar_year(year) != NULL;
}

static bool is_on(station_month_day_t md, station_date_t d)
{
    return md.month == d.month && md.day == d.day;
}

static bool falls_on(station_holiday_t h, station_date_t d)
{
    const holiday_info_t *info = &HOLIDAYS[h];
    if (info->kind == SOLAR) {
        return info->month == d.month && info->day == d.day;
    }
    const station_lunar_year_t *y = lunar_year(d.year);
    if (y == NULL) {
        return false;
    }
    switch (h) {
    case STATION_HOLIDAY_TET: {
        // Three days from lunar 1/1; lunar months are at least 29 days long.
        const station_date_t first = {y->year, y->tet.month, y->tet.day};
        const int32_t offset = station_days_from_civil(d) - station_days_from_civil(first);
        return offset >= 0 && offset <= 2;
    }
    case STATION_HOLIDAY_LANTERN:
        return is_on(y->lantern, d);
    case STATION_HOLIDAY_HUNG_KINGS:
        return is_on(y->hung_kings, d);
    case STATION_HOLIDAY_MID_AUTUMN:
        return is_on(y->mid_autumn, d);
    case STATION_HOLIDAY_KITCHEN_GODS:
        return is_on(y->kitchen_gods, d);
    default:
        return false;
    }
}

int station_holidays_on(station_date_t d, uint32_t mask, station_holiday_t *out, int max)
{
    int n = 0;
    for (int h = 0; h < STATION_HOLIDAY_COUNT && n < max; ++h) {
        if ((mask & (1u << h)) != 0 && falls_on((station_holiday_t)h, d)) {
            out[n++] = (station_holiday_t)h;
        }
    }
    return n;
}
