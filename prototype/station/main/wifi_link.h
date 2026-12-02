#pragma once

// Station-mode Wi-Fi for one wake. Tries the channel and access point of the
// last success first (kept in RTC memory), then a normal scan. Neither this
// code nor the Wi-Fi library (its INFO messages are switched off) logs the
// network name, the router's MAC or the LAN address. The driver's NVS use is
// off (nvs_enable = 0, WIFI_STORAGE_RAM): the stock firmware's saved Wi-Fi
// settings are neither read nor written.

#include "esp_err.h"

// Connects and waits for an IP address for at most timeout_ms in total.
// elapsed_ms (may be NULL) receives the time taken, rssi (may be NULL) the signal
// strength in dBm, 0 when unknown.
esp_err_t wifi_link_up(const char *ssid, const char *password, int timeout_ms, int *elapsed_ms,
                       int *rssi);
// Disconnect, stop and deinit: the radio is off afterwards.
void wifi_link_down(void);
