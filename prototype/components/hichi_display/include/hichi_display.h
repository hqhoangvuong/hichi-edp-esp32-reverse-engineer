#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

enum {
    HICHI_DISPLAY_WIDTH = 400,
    HICHI_DISPLAY_HEIGHT = 300,
    HICHI_DISPLAY_ROW_BYTES = HICHI_DISPLAY_WIDTH / 4,
    HICHI_DISPLAY_FRAME_BYTES = HICHI_DISPLAY_ROW_BYTES * HICHI_DISPLAY_HEIGHT,
};

// Pixels are row-major and most significant first, using indices black (0),
// white (1), yellow (2) and red (3). Call from a single task with SPI2 available.
// The buffer must remain valid and unchanged for the duration of the call.
// On success, refreshed indicates whether the panel was updated.
esp_err_t hichi_display_show(const uint8_t *frame, size_t size, bool *refreshed);

// Runs a full baseline and six paced 40 x 40 region tests. The baseline must
// have a white upper-right test region at x=240..279, y=32..71.
esp_err_t hichi_display_benchmark(const uint8_t *frame, size_t size);
