#pragma once

// Station-mode Wi-Fi for one wake. Tries the channel and access point of the
// last success first (kept in RTC memory), then a normal scan. Credentials are
// never logged. Configuration stays in RAM (WIFI_STORAGE_RAM), so nothing is
// written to the Wi-Fi namespaces of NVS.

#include "esp_err.h"

// Connects and waits for an IP address for at most timeout_ms in total.
// elapsed_ms (may be NULL) receives the time taken.
esp_err_t wifi_link_up(const char *ssid, const char *password, int timeout_ms, int *elapsed_ms);
// Disconnect, stop and deinit: the radio is off afterwards.
void wifi_link_down(void);
