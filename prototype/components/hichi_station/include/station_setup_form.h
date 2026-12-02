#pragma once

// The form posted by the setup page (spec 5.7). Plain C.

#include <stdbool.h>
#include <stddef.h>

#include "station_settings.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { STATION_FORM_MAX = 8192 };  // longer bodies are refused by the server

// Parses application/x-www-form-urlencoded over a copy of current. True: *out
// is valid and has a network name. False: error holds a short message (the
// first mistake), *out is untouched and, if given, *draft holds the parts that
// could be read, to show the form again. Keys: ssid, password, open, city
// (index or "custom"), place, lat, lon, start, end, offset, h0..h14, birthdays
// ("DD/MM[/YYYY] Name" lines). Unknown keys are ignored, of repeated keys the
// first counts. An empty password keeps the saved one when the network name is
// unchanged.
bool station_setup_form_apply(const char *body, size_t len, const station_settings_t *current,
                              station_settings_t *out, station_settings_t *draft, char *error,
                              size_t error_size);

#ifdef __cplusplus
}
#endif
