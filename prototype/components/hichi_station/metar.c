#include <stdio.h>
#include <string.h>

#include "json_doc.h"
#include "station_metar.h"

enum { MAX_TOKENS = 128 };

bool station_metar_airport_ok(const char *code)
{
    for (int i = 0; i < 4; ++i) {
        if (code[i] < 'A' || code[i] > 'Z') {
            return false;
        }
    }
    return code[4] == '\0';
}

bool station_metar_url(const char *airport, char *out, size_t size)
{
    if (!station_metar_airport_ok(airport)) {
        return false;
    }
    const int n = snprintf(out, size, "https://aviationweather.gov/api/data/metar?ids=%s&format=json",
                           airport);
    return n > 0 && (size_t)n < size;
}

// ---- weather groups ----

// Strength of a sky in a report: the strongest group wins.
static int strength(station_sky_t sky)
{
    switch (sky) {
    case STATION_SKY_THUNDER: return 4;
    case STATION_SKY_RAIN: return 3;
    case STATION_SKY_DRIZZLE: return 2;
    case STATION_SKY_FOG: return 1;
    default: return 0;
    }
}

static bool pair_is(const char *p, const char *two)
{
    return p[0] == two[0] && p[1] == two[1];
}

// One group such as "+TSRA", "VCTS" or "MIFG"; STATION_SKY_COUNT when it has nothing that counts.
static station_sky_t group_sky(const char *g, size_t n)
{
    if (n > 0 && (g[0] == '+' || g[0] == '-')) {
        ++g;
        --n;
    }
    if (n >= 2 && pair_is(g, "RE")) {  // recent weather
        return STATION_SKY_COUNT;
    }
    if (n >= 2 && pair_is(g, "VC")) {  // nearby: only a thunderstorm counts
        return n == 4 && pair_is(g + 2, "TS") ? STATION_SKY_THUNDER : STATION_SKY_COUNT;
    }
    station_sky_t best = STATION_SKY_COUNT;
    bool partial_fog = false;  // shallow, patches or partial
    for (size_t i = 0; i + 1 < n; i += 2) {
        const char *p = g + i;
        station_sky_t sky = STATION_SKY_COUNT;
        if (pair_is(p, "MI") || pair_is(p, "BC") || pair_is(p, "PR")) {
            partial_fog = true;
        } else if (pair_is(p, "TS")) {
            sky = STATION_SKY_THUNDER;
        } else if (pair_is(p, "RA") || pair_is(p, "SH")) {
            sky = STATION_SKY_RAIN;
        } else if (pair_is(p, "DZ")) {
            sky = STATION_SKY_DRIZZLE;
        } else if (pair_is(p, "FG")) {
            sky = STATION_SKY_FOG;
        }
        if (sky == STATION_SKY_FOG && partial_fog) {
            continue;
        }
        if (sky != STATION_SKY_COUNT && (best == STATION_SKY_COUNT || strength(sky) > strength(best))) {
            best = sky;
        }
    }
    return best;
}

bool station_metar_sky(const char *wx, size_t len, station_sky_t *out)
{
    station_sky_t best = STATION_SKY_COUNT;
    size_t start = 0;
    while (start < len) {
        size_t end = start;
        while (end < len && wx[end] != ' ') {
            ++end;
        }
        const station_sky_t sky = group_sky(wx + start, end - start);
        if (sky != STATION_SKY_COUNT && (best == STATION_SKY_COUNT || strength(sky) > strength(best))) {
            best = sky;
        }
        start = end + 1;
    }
    if (best == STATION_SKY_COUNT) {
        return false;
    }
    *out = best;
    return true;
}

// ---- reply ----

bool station_metar_parse(const char *json, size_t len, const char *airport, int64_t now_utc,
                         station_metar_t *out)
{
    jsmntok_t tokens[MAX_TOKENS];
    json_doc_t d;
    if (!json_doc_parse(&d, tokens, MAX_TOKENS, json, len) || tokens[0].type != JSMN_ARRAY) {
        return false;
    }
    const int report = json_element(&d, 0, 0);
    const int icao = json_member(&d, report, "icaoId");
    if (icao < 0 || d.tok[icao].type != JSMN_STRING || !json_token_is(&d, icao, airport)) {
        return false;
    }
    station_metar_t m = {0};
    double observed;
    if (!json_number(&d, json_member(&d, report, "obsTime"), &observed) || observed < 0 ||
        observed > 1e11 || observed != (double)(int64_t)observed ||
        !json_temperature(&d, json_member(&d, report, "temp"), &m.temp_c)) {
        return false;
    }
    m.observed_utc = (int64_t)observed;
    if (now_utc - m.observed_utc > STATION_METAR_MAX_AGE_S ||
        m.observed_utc - now_utc > STATION_METAR_MAX_FUTURE_S) {
        return false;
    }
    const int wx = json_member(&d, report, "wxString");  // absent or null: no weather
    if (wx >= 0 && d.tok[wx].type == JSMN_STRING) {
        m.has_sky = station_metar_sky(json + d.tok[wx].start,
                                      (size_t)(d.tok[wx].end - d.tok[wx].start), &m.sky);
    }
    *out = m;
    return true;
}

// ---- merging ----

void station_metar_apply(const station_metar_t *m, int64_t now_utc, station_forecast_t *f)
{
    f->temp_c = m->temp_c;
    if (m->has_sky) {
        f->sky_now = m->sky;
    } else if (strength(f->sky_now) > 0) {  // the airport saw none of the model's wet weather
        f->sky_now = STATION_SKY_CLOUDY;
    }
    const station_date_t today = station_local_from_utc(now_utc).date;
    for (int k = 0; k < 2; ++k) {
        if (station_date_equal(f->day[k], today)) {
            if (m->temp_c > f->high_c[k]) {
                f->high_c[k] = m->temp_c;
            }
            if (m->temp_c < f->low_c[k]) {
                f->low_c[k] = m->temp_c;
            }
        }
    }
}
