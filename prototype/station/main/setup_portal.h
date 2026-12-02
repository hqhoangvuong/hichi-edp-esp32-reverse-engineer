#pragma once

// The phone setup: a WPA2 access point with a captive portal and the setup
// page (spec 5.7). Neither this code nor the Wi-Fi library logs the network
// name, its password or a phone's MAC address.

#include "esp_err.h"
#include "station_settings.h"

// Runs until the form is saved or timeout_s passes, then switches everything
// off again. ESP_OK: the new settings are in NVS. ESP_ERR_TIMEOUT: nobody saved.
esp_err_t setup_portal_run(const char *ssid, const char *password, const station_settings_t *current,
                           int timeout_s);
