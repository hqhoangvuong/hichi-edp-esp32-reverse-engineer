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
    // Panel spec: refresh at least every 24 h to avoid ghosting.
    HICHI_DISPLAY_DEFAULT_MAX_AGE_S = 24 * 60 * 60,
};

typedef enum {
    HICHI_DISPLAY_REFRESHED,
    HICHI_DISPLAY_UNCHANGED,             // same frame, shown less than max age ago
    HICHI_DISPLAY_DEFERRED_TEMPERATURE,  // ambient outside 0..40 C, panel untouched
} hichi_display_outcome_t;

typedef struct {
    // Ambient temperature near the panel, e.g. from the board NTC. When known
    // and outside the panel's rated 0..40 C, no refresh is attempted.
    bool temperature_known;
    float temperature_c;
    // Refresh an unchanged frame again after this many seconds.
    // 0 selects HICHI_DISPLAY_DEFAULT_MAX_AGE_S.
    uint32_t max_age_s;
} hichi_display_options_t;

// Pixels are row-major and most significant first, using indices black (0),
// white (1), yellow (2) and red (3). Call from a single task with SPI2 available.
// The buffer may live in any memory (it is streamed through a DMA bounce
// buffer) and must remain unchanged for the duration of the call.
//
// The record in NVS namespace "hichi_epd" holds the SHA-256 of the frame last
// shown, the system time (time(), which keeps running across deep sleep) when
// it was shown, and the clock run: a value in RTC memory that survives deep
// sleep and starts anew after any other reset. If the frame matches, the
// record is from the current run and younger than the maximum age, the panel
// is not touched. So the first update after a reset always refreshes, and a
// clock that went backwards counts as expired. Otherwise the stock cold-boot
// sequence runs with two documented deviations (reset, init with PLL 75 Hz,
// white RAM fill, frame, full refresh ~14 s, power off, 100 ms settle,
// hibernate, GPIO3 low) and the record is saved. A BUSY timeout (50 s) stops
// the sequence without further panel commands. options may be NULL for
// defaults (temperature unknown).
esp_err_t hichi_display_update(const uint8_t *frame, size_t size,
                               const hichi_display_options_t *options,
                               hichi_display_outcome_t *outcome);

// hichi_display_update() with default options. refreshed is true only for
// HICHI_DISPLAY_REFRESHED.
esp_err_t hichi_display_show(const uint8_t *frame, size_t size, bool *refreshed);

// Diagnostic for the frame-rate experiment (reverse-engineering/
// PANEL-RESEARCH.md, "Faster refresh"). One full stock update in which only
// the PLL byte (0x30) is pll instead of the default 0x04; pll must be 0..7
// (FR[2:0], dynamic frame rate off). The frame record is invalidated, so the
// next hichi_display_update() refreshes. Not for normal use.
esp_err_t hichi_display_frame_rate_test(const uint8_t *frame, size_t size, uint8_t pll);

// Runs a full baseline and six paced 40 x 40 region tests. The baseline must
// have a white upper-right test region at x=240..279, y=32..71.
esp_err_t hichi_display_benchmark(const uint8_t *frame, size_t size);
