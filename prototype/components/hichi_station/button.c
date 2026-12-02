#include "station_button.h"

station_button_t station_button_decide(bool woken_by_button, uint32_t held_ms)
{
    if (!woken_by_button) {
        return STATION_BUTTON_NONE;
    }
    return held_ms >= STATION_LONG_PRESS_MS ? STATION_BUTTON_LONG : STATION_BUTTON_SHORT;
}
