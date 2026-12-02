#pragma once

// Internet time (SNTP, pool.ntp.org). Sets the system clock, which keeps
// running through deep sleep.

#include "esp_err.h"

// Tries up to three times, attempt_ms each. lwIP delays each request by a random
// 0-5 s and repeats it only after 15 s, so a fresh attempt is what recovers from
// a lost reply within one wake.
esp_err_t time_sync(int attempt_ms);
