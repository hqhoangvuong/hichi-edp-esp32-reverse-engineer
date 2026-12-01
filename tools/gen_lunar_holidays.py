#!/usr/bin/env python3
"""Generate the Vietnamese lunar-holiday table for prototype/components/hichi_station.

Computes the Vietnamese lunisolar calendar (time zone UTC+7) from astronomy,
following Jean Meeus, "Astronomical Algorithms" (2nd ed.): new moons from
chapter 49 and the Sun's apparent longitude from chapter 25. Standard library
only. Rules:

  * A lunar month starts on the local civil day of its new moon.
  * Month 11 of year Y is the month containing the December solstice of Y.
  * If 13 months lie between two months 11, the first month after the earlier
    month 11 that contains no principal solar term (longitude multiple of 30 deg)
    is a leap month and repeats the previous month's number.

Usage:
    python3 tools/gen_lunar_holidays.py            # write lunar_holidays.c
    python3 tools/gen_lunar_holidays.py --check    # exit 1 if the file is stale
"""
import argparse
import math
import sys
from datetime import date, timedelta
from functools import lru_cache
from pathlib import Path

OUT = (Path(__file__).resolve().parent.parent / 'prototype' / 'components' / 'hichi_station'
       / 'lunar_holidays.c')
TZ_DAYS = 7 / 24
SYNODIC = 29.530588861
JD_EPOCH_K0 = 2451550.09766  # mean new moon of 2000-01-06
JDN_1970 = 2440588           # Julian Day Number of 1970-01-01


def _sin(deg):
    return math.sin(math.radians(deg))


def delta_t_days(jde):
    """TT - UT (Espenak and Meeus polynomials), in days."""
    y = 2000 + (jde - 2451545.0) / 365.25
    if y < 2050:
        t = y - 2000
        seconds = 62.92 + 0.32217 * t + 0.005589 * t * t
    else:
        u = (y - 1820) / 100
        seconds = -20 + 32 * u * u - 0.5628 * (2150 - y)
    return seconds / 86400


def new_moon_jde(k):
    """Julian Ephemeris Day of new moon number k (k = 0: 2000-01-06)."""
    t = k / 1236.85
    jde = (JD_EPOCH_K0 + SYNODIC * k + 0.00015437 * t**2 - 0.000000150 * t**3
           + 0.00000000073 * t**4)
    e = 1 - 0.002516 * t - 0.0000074 * t**2
    m = 2.5534 + 29.10535670 * k - 0.0000014 * t**2 - 0.00000011 * t**3
    mp = (201.5643 + 385.81693528 * k + 0.0107582 * t**2 + 0.00001238 * t**3
          - 0.000000058 * t**4)
    f = (160.7108 + 390.67050284 * k - 0.0016118 * t**2 - 0.00000227 * t**3
         + 0.000000011 * t**4)
    om = 124.7746 - 1.56375588 * k + 0.0020672 * t**2 + 0.00000215 * t**3
    terms = (
        (-0.40720, 1, (0, 1, 0, 0)), (0.17241, e, (1, 0, 0, 0)), (0.01608, 1, (0, 2, 0, 0)),
        (0.01039, 1, (0, 0, 2, 0)), (0.00739, e, (-1, 1, 0, 0)), (-0.00514, e, (1, 1, 0, 0)),
        (0.00208, e * e, (2, 0, 0, 0)), (-0.00111, 1, (0, 1, -2, 0)), (-0.00057, 1, (0, 1, 2, 0)),
        (0.00056, e, (1, 2, 0, 0)), (-0.00042, 1, (0, 3, 0, 0)), (0.00042, e, (1, 0, 2, 0)),
        (0.00038, e, (1, 0, -2, 0)), (-0.00024, e, (-1, 2, 0, 0)), (-0.00017, 1, (0, 0, 0, 1)),
        (-0.00007, 1, (2, 1, 0, 0)), (0.00004, 1, (0, 2, -2, 0)), (0.00004, 1, (3, 0, 0, 0)),
        (0.00003, 1, (1, 1, -2, 0)), (0.00003, 1, (0, 2, 2, 0)), (-0.00003, 1, (1, 1, 2, 0)),
        (0.00003, 1, (-1, 1, 2, 0)), (-0.00002, 1, (-1, 1, -2, 0)), (-0.00002, 1, (1, 3, 0, 0)),
        (0.00002, 1, (0, 4, 0, 0)),
    )
    for coefficient, factor, (cm, cmp, cf, co) in terms:
        jde += coefficient * factor * _sin(cm * m + cmp * mp + cf * f + co * om)
    planetary = (
        (0.000325, 299.77, 0.107408), (0.000165, 251.88, 0.016321), (0.000164, 251.83, 26.651886),
        (0.000126, 349.42, 36.412478), (0.000110, 84.66, 18.206239), (0.000062, 141.74, 53.303771),
        (0.000060, 207.14, 2.453732), (0.000056, 154.84, 7.306860), (0.000047, 34.52, 27.261239),
        (0.000042, 207.19, 0.121824), (0.000040, 291.34, 1.844379), (0.000037, 161.72, 24.198154),
        (0.000035, 239.56, 25.513099), (0.000023, 331.55, 3.592518),
    )
    for i, (coefficient, a0, a1) in enumerate(planetary):
        argument = a0 + a1 * k - (0.009173 * t * t if i == 0 else 0)
        jde += coefficient * _sin(argument)
    return jde


def sun_longitude(jde):
    """Apparent geocentric longitude of the Sun in degrees [0, 360)."""
    t = (jde - 2451545.0) / 36525
    l0 = 280.46646 + 36000.76983 * t + 0.0003032 * t * t
    m = 357.52911 + 35999.05029 * t - 0.0001537 * t * t
    c = ((1.914602 - 0.004817 * t - 0.000014 * t * t) * _sin(m)
         + (0.019993 - 0.000101 * t) * _sin(2 * m) + 0.000289 * _sin(3 * m))
    omega = 125.04 - 1934.136 * t
    return (l0 + c - 0.00569 - 0.00478 * _sin(omega)) % 360


def local_day(jde):
    """Julian Day Number of the UTC+7 civil day containing the instant jde."""
    return math.floor(jde - delta_t_days(jde) + 0.5 + TZ_DAYS)


def new_moon_day(k):
    return local_day(new_moon_jde(k))


def principal_segment(jdn):
    """floor(longitude / 30 deg) at local midnight starting civil day jdn."""
    ut = jdn - 0.5 - TZ_DAYS
    return int(sun_longitude(ut + delta_t_days(ut)) // 30)


def december_solstice_day(year):
    jde = date_to_jdn(date(year, 12, 21)) + 0.0
    for _ in range(50):
        step = 58 * _sin(270 - sun_longitude(jde))
        jde += step
        if abs(step) < 1e-7:
            break
    return local_day(jde)


def date_to_jdn(d):
    return d.toordinal() - date(1970, 1, 1).toordinal() + JDN_1970


def jdn_to_date(jdn):
    return date(1970, 1, 1) + timedelta(days=jdn - JDN_1970)


@lru_cache(maxsize=None)
def month11_k(year):
    """New moon number k whose month contains the December solstice of year."""
    solstice = december_solstice_day(year)
    k = math.floor((date_to_jdn(date(year, 12, 21)) - JD_EPOCH_K0) / SYNODIC) + 1
    while new_moon_day(k) > solstice:
        k -= 1
    while new_moon_day(k + 1) <= solstice:
        k += 1
    return k


@lru_cache(maxsize=None)
def period_months(base):
    """Months from month 11 of lunar year base up to the next month 11:
    list of (start_jdn, month_number, lunar_year, leap)."""
    k0, k1 = month11_k(base), month11_k(base + 1)
    starts = [new_moon_day(k) for k in range(k0, k1 + 1)]
    count = k1 - k0
    leap_index = None
    if count == 13:
        for i in range(1, 13):
            if principal_segment(starts[i]) == principal_segment(starts[i + 1]):
                leap_index = i
                break
    months = []
    number, year = 11, base
    for i in range(count):
        leap = i == leap_index
        if i > 0 and not leap:
            number = number % 12 + 1
            if number == 1:
                year = base + 1
        months.append((starts[i], number, year, leap))
    return months


def lunar_date(d):
    """(lunar day, lunar month, lunar year, leap month) of a solar date."""
    jdn = date_to_jdn(d)
    base = d.year if date_to_jdn(d) >= new_moon_day(month11_k(d.year)) else d.year - 1
    for start, number, year, leap in reversed(period_months(base)):
        if start <= jdn:
            return (jdn - start + 1, number, year, leap)
    raise ValueError(f'no lunar month for {d}')


def solar_from_lunar(day, month, year):
    """Solar date of a (non-leap) lunar date."""
    base = year if month >= 11 else year - 1
    for start, number, lunar_year, leap in period_months(base):
        if number == month and lunar_year == year and not leap:
            return jdn_to_date(start + day - 1)
    raise ValueError(f'lunar {day}/{month}/{year} not found')


def holiday_dates(year):
    """Solar dates in solar year `year` of the lunar holidays the station marks."""
    return {
        'tet': solar_from_lunar(1, 1, year),
        'lantern': solar_from_lunar(15, 1, year),
        'hung_kings': solar_from_lunar(10, 3, year),
        'mid_autumn': solar_from_lunar(15, 8, year),
        'kitchen_gods': solar_from_lunar(23, 12, year - 1),
    }


def render(first, last):
    lines = [
        '// Generated by tools/gen_lunar_holidays.py. Do not edit.',
        f'// Solar dates of Vietnamese lunar holidays (UTC+7), {first}-{last}:',
        '// Tet (1/1), Lantern (15/1), Hung Kings (10/3), Mid-Autumn (15/8), Kitchen Gods (23/12).',
        '',
        '#include "station_lunar.h"',
        '',
        'const station_lunar_year_t station_lunar_years[] = {',
    ]
    for year in range(first, last + 1):
        h = holiday_dates(year)
        for key, value in h.items():
            if value.year != year:
                raise SystemExit(f'{key} of {year} falls in {value.year}')
        cells = ', '.join(f'{{{h[key].month}, {h[key].day}}}'
                          for key in ('tet', 'lantern', 'hung_kings', 'mid_autumn', 'kitchen_gods'))
        lines.append(f'    {{{year}, {cells}}},')
    lines += [
        '};',
        'const size_t station_lunar_year_count =',
        '    sizeof(station_lunar_years) / sizeof(station_lunar_years[0]);',
        '',
    ]
    return '\n'.join(lines)


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--first', type=int, default=2026)
    parser.add_argument('--last', type=int, default=2060)
    parser.add_argument('--out', type=Path, default=OUT)
    parser.add_argument('--check', action='store_true',
                        help='compare with the existing file instead of writing it')
    args = parser.parse_args()
    text = render(args.first, args.last)
    if args.check:
        current = args.out.read_text(encoding='utf-8').replace('\r\n', '\n') if args.out.exists() else ''
        if current != text:
            print(f'{args.out} is stale; run tools/gen_lunar_holidays.py', file=sys.stderr)
            return 1
        return 0
    args.out.write_text(text, encoding='utf-8', newline='\n')
    print(f'wrote {args.out} ({args.last - args.first + 1} years)')
    return 0


if __name__ == '__main__':
    sys.exit(main())
