#pragma once

// HTTPS GET of the forecast with the ESP-IDF certificate bundle.

#include <stddef.h>

#include "esp_err.h"

// Reads at most size - 1 bytes into body and NUL-terminates it. A larger body
// gives ESP_ERR_INVALID_SIZE, an HTTP status other than 200 gives ESP_FAIL.
// timeout_ms applies to each network operation (ESP-IDF client semantics).
esp_err_t weather_fetch(const char *url, char *body, size_t size, size_t *length, int timeout_ms);
