#pragma once

// What a press of the button means (spec 5.7). Plain C.

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    STATION_BUTTON_NONE,
    STATION_BUTTON_SHORT,  // refresh now
    STATION_BUTTON_LONG,   // open setup
} station_button_t;

enum { STATION_LONG_PRESS_MS = 3000 };

// held_ms is how long the button has stayed low since the app started, after
// a wake by the button.
station_button_t station_button_decide(bool woken_by_button, uint32_t held_ms);

#ifdef __cplusplus
}
#endif
