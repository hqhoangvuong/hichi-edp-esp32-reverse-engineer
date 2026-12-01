#pragma once

// Internet time (SNTP, pool.ntp.org). Sets the system clock, which keeps
// running through deep sleep.

#include "esp_err.h"

esp_err_t time_sync(int timeout_ms);
