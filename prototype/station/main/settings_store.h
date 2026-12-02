#pragma once

// The station's settings in NVS: namespace "station", key "cfg" (spec 5.7).
// The stock firmware's keys are never read or written, and NVS is never erased.
// No setting value is logged.

#include "esp_err.h"
#include "station_settings.h"

// ESP_OK with the saved settings, ESP_ERR_NOT_FOUND when there are none.
// Another error: NVS cannot be used, or the data is not valid. In every case
// but ESP_OK, *out holds the defaults.
esp_err_t settings_store_load(station_settings_t *out);
// Saves, commits and reads back.
esp_err_t settings_store_save(const station_settings_t *s);
