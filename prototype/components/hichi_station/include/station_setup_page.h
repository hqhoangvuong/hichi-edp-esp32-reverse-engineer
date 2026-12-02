#pragma once

// The setup page shown on the phone (spec 5.7). Plain C, no scripts, nothing
// loaded from anywhere else.

#include <stddef.h>

#include "station_settings.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { STATION_PAGE_MAX = 16384 };

// Writes the whole HTML document with the current values and, when error is
// not NULL, that message. The saved Wi-Fi password is never in it. Returns the
// length (without the NUL), 0 when it does not fit.
size_t station_setup_page_render(const station_settings_t *s, const char *error, char *out,
                                 size_t size);
// The answer to a successful save.
size_t station_setup_saved_render(char *out, size_t size);

#ifdef __cplusplus
}
#endif
