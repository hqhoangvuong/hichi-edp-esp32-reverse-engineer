#pragma once

// The form posted by the setup page (spec 5.7). Plain C.

#include <stdbool.h>
#include <stddef.h>

#include "station_settings.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { STATION_FORM_MAX = 8192 };  // longer bodies are refused by the server

// What the page shows: the fields as text, exactly as typed or as saved. There
// is no password in it.
typedef struct {
    char ssid[65], place[65], latitude[24], longitude[24], start[8], end[8], offset[16], city[16];
    char airport[16];
    char birthdays[2048];  // one per line
    bool open;
    uint32_t holiday_mask;
} station_setup_values_t;

// Parses application/x-www-form-urlencoded over a copy of current. True: *out
// is valid and has a network name. False: error holds a short message and *out
// is untouched. Keys: ssid, password, open, city (index or "custom"), place,
// lat, lon, airport, start, end, offset, h0..h14, birthdays ("DD/MM[/YYYY] Name"
// lines). The airport loses spaces at both ends and is stored in upper case.
// Unknown keys are ignored, of repeated keys the first counts. An empty
// password keeps the saved one when the network name is unchanged; an empty
// place with a listed city is that city's name.
bool station_setup_form_apply(const char *body, size_t len, const station_settings_t *current,
                              station_settings_t *out, char *error, size_t error_size);
// The typed fields of a posted form, to show them again after a mistake. A
// field that cannot be decoded is left empty.
void station_setup_values_from_form(const char *body, size_t len, station_setup_values_t *out);
// The fields for saved settings. The place is empty when it is the city's name.
void station_setup_values_from_settings(const station_settings_t *s, station_setup_values_t *out);

#ifdef __cplusplus
}
#endif
