#include <stdio.h>
#include <string.h>

#include "json_doc.h"
#include "station_forecast.h"

enum { MAX_TOKENS = 128 };

station_sky_t station_sky_from_wmo(int code)
{
    if (code == 0) {
        return STATION_SKY_CLEAR;
    }
    if (code == 1 || code == 2) {
        return STATION_SKY_PARTLY_CLOUDY;
    }
    if (code == 45 || code == 48) {
        return STATION_SKY_FOG;
    }
    if (code >= 51 && code <= 57) {
        return STATION_SKY_DRIZZLE;
    }
    if ((code >= 61 && code <= 67) || (code >= 80 && code <= 82)) {
        return STATION_SKY_RAIN;
    }
    if (code >= 95 && code <= 99) {
        return STATION_SKY_THUNDER;
    }
    return STATION_SKY_CLOUDY;  // 3, snow and anything unknown
}

static bool plain_decimal(const char *s)
{
    size_t i = 0, digits = 0;
    if (s[i] == '-') {
        ++i;
    }
    while (s[i] >= '0' && s[i] <= '9') {
        ++i;
        ++digits;
    }
    if (digits == 0) {
        return false;
    }
    if (s[i] == '.') {
        ++i;
        size_t fraction = 0;
        while (s[i] >= '0' && s[i] <= '9') {
            ++i;
            ++fraction;
        }
        if (fraction == 0) {
            return false;
        }
    }
    return s[i] == '\0' && i <= 16;
}

bool station_forecast_url(const char *latitude, const char *longitude, char *out, size_t size)
{
    if (!plain_decimal(latitude) || !plain_decimal(longitude)) {
        return false;
    }
    const int n = snprintf(out, size,
                           "https://api.open-meteo.com/v1/forecast?latitude=%s&longitude=%s"
                           "&current=temperature_2m,weather_code&daily=weather_code,"
                           "temperature_2m_max,temperature_2m_min,precipitation_probability_max"
                           "&timezone=Asia%%2FBangkok&forecast_days=2",
                           latitude, longitude);
    return n > 0 && (size_t)n < size;
}

// ---- reply ----

static bool sky(const json_doc_t *d, int i, station_sky_t *out)
{
    double v;
    if (!json_number(d, i, &v) || v < -1000.0 || v > 1000.0) {
        return false;
    }
    *out = station_sky_from_wmo((int)v);
    return true;
}

static bool date(const json_doc_t *d, int i, station_date_t *out)
{
    if (i < 0 || d->tok[i].type != JSMN_STRING || d->tok[i].end - d->tok[i].start != 10) {
        return false;
    }
    const char *s = d->json + d->tok[i].start;
    for (int k = 0; k < 10; ++k) {
        const bool dash = k == 4 || k == 7;
        if (dash ? s[k] != '-' : (s[k] < '0' || s[k] > '9')) {
            return false;
        }
    }
    const int y = (s[0] - '0') * 1000 + (s[1] - '0') * 100 + (s[2] - '0') * 10 + (s[3] - '0');
    const int m = (s[5] - '0') * 10 + (s[6] - '0');
    const int day = (s[8] - '0') * 10 + (s[9] - '0');
    if (m < 1 || m > 12 || day < 1 || day > station_days_in_month(y, m)) {
        return false;
    }
    *out = (station_date_t){(int16_t)y, (uint8_t)m, (uint8_t)day};
    return true;
}

static uint8_t rain(const json_doc_t *d, int i)
{
    double v;
    if (json_is_null(d, i) || !json_number(d, i, &v)) {
        return 0;
    }
    const int pct = json_round(v);
    return (uint8_t)(pct < 0 ? 0 : pct > 100 ? 100 : pct);
}

bool station_forecast_parse(const char *json, size_t len, station_forecast_t *out)
{
    jsmntok_t tokens[MAX_TOKENS];
    json_doc_t d;
    if (!json_doc_parse(&d, tokens, MAX_TOKENS, json, len) || tokens[0].type != JSMN_OBJECT) {
        return false;
    }
    const int error = json_member(&d, 0, "error");
    if (error >= 0 && json_token_is(&d, error, "true")) {
        return false;
    }
    station_forecast_t f;
    memset(&f, 0, sizeof(f));
    const int current = json_member(&d, 0, "current");
    if (!json_temperature(&d, json_member(&d, current, "temperature_2m"), &f.temp_c) ||
        !sky(&d, json_member(&d, current, "weather_code"), &f.sky_now)) {
        return false;
    }
    const int daily = json_member(&d, 0, "daily");
    const int times = json_member(&d, daily, "time");
    const int codes = json_member(&d, daily, "weather_code");
    const int highs = json_member(&d, daily, "temperature_2m_max");
    const int lows = json_member(&d, daily, "temperature_2m_min");
    const int rains = json_member(&d, daily, "precipitation_probability_max");
    for (int k = 0; k < 2; ++k) {
        if (!date(&d, json_element(&d, times, k), &f.day[k]) ||
            !sky(&d, json_element(&d, codes, k), &f.sky[k]) ||
            !json_temperature(&d, json_element(&d, highs, k), &f.high_c[k]) ||
            !json_temperature(&d, json_element(&d, lows, k), &f.low_c[k])) {
            return false;
        }
        f.rain_pct[k] = rain(&d, json_element(&d, rains, k));
    }
    *out = f;
    return true;
}

void station_weather_build(const station_weather_cache_t *cache, int64_t now_utc, bool evening,
                           const char *place, station_weather_t *out)
{
    memset(out, 0, sizeof(*out));
    out->mode = STATION_WEATHER_NONE;
    if (!cache->valid) {
        return;
    }
    const station_date_t today = station_local_from_utc(now_utc).date;
    const station_date_t target = evening ? station_add_days(today, 1) : today;
    const station_forecast_t *f = &cache->forecast;
    int day = -1;
    for (int k = 0; k < 2; ++k) {
        if (station_date_equal(f->day[k], target)) {
            day = k;
            break;
        }
    }
    if (day < 0) {
        return;
    }
    out->mode = evening ? STATION_WEATHER_TOMORROW : STATION_WEATHER_CURRENT;
    out->temp_c = evening ? 0 : f->temp_c;
    out->sky = evening ? f->sky[day] : f->sky_now;
    out->high_c = f->high_c[day];
    out->low_c = f->low_c[day];
    out->rain_pct = f->rain_pct[day];
    const int64_t age_s = now_utc - cache->fetched_utc;
    out->stale = age_s < 0 || age_s > STATION_STALE_AFTER_S;  // < 0: the clock went back
    const station_local_t fetched = station_local_from_utc(cache->fetched_utc);
    out->fetched_date = fetched.date;
    out->fetched_hour = fetched.hour;
    out->fetched_minute = fetched.minute;
    snprintf(out->place, sizeof(out->place), "%s", place != NULL ? place : "");
}
