#pragma once

// The e-paper shown while the station waits for the phone (spec 5.7), and the
// random name and password of its access point. Plain C.

#include <stdint.h>

#include "hichi_gfx.h"
#include "station_icons.h"

#ifdef __cplusplus
extern "C" {
#endif

// ssid "Hichi-" and 4 characters, password 10 characters, from
// "abcdefghjkmnpqrstuvwxyz23456789" (no i, l, o, 0 or 1). 14 random bytes.
void station_setup_credentials(const uint8_t random[14], char ssid[11], char password[11]);
void station_setup_texts(const char **title, const char **join, const char **network,
                         const char **password, const char **open, const char **note);
// Steps, network name, password and address; bottom bar with the power icon.
void station_setup_screen_draw(const char *ssid, const char *password, const char *address,
                               const station_power_t *power, uint8_t frame[HICHI_GFX_FRAME_BYTES]);

#ifdef __cplusplus
}
#endif
