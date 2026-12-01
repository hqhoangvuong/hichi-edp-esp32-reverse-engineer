#include "station_screen.h"

static int first_column(int year, int month)
{
    return station_weekday((station_date_t){(int16_t)year, (uint8_t)month, 1});
}

int station_grid_rows(int year, int month)
{
    return (first_column(year, month) + station_days_in_month(year, month) + 6) / 7;
}

void station_grid_cell(int year, int month, int day, int *x, int *y, int *w, int *h)
{
    const int index = first_column(year, month) + day - 1;
    const int col = index % 7, row = index / 7;
    *x = col * HICHI_GFX_WIDTH / 7;
    *w = (col + 1) * HICHI_GFX_WIDTH / 7 - *x;
    *h = (STATION_GRID_BOTTOM - STATION_GRID_TOP) / station_grid_rows(year, month);
    *y = STATION_GRID_TOP + row * *h;
}
