#pragma once

// Finds out which pin the board button pulls low (seller schematic: GPIO2,
// with "GPIO21" written beside the switch). Inputs only, internal pull-ups on.

// Samples GPIO2 and GPIO21 every 50 ms for the given time and logs
// "button probe: GPIO2 low in N of M samples, GPIO21 low in K of M samples".
void button_probe_window(int seconds);
