#pragma once

// The button on GPIO2 (active low, 4.7 kOhm pull-up on the board) as a wake
// source and a press that means refresh or setup.

#include "station_button.h"

// Call first in app_main, before any delay: measures for at most 3 s how long
// the button stays low after a wake by it.
station_button_t button_wake_check(void);
// Before deep sleep: waits up to 10 s for a release and then lets a press wake
// the chip. A button that stays low is left out, so that it cannot wake it over
// and over; the timer still does.
void button_wake_arm(void);
