#pragma once

#include <stdint.h>

#include "hichi_gfx.h"

// Sample weather + calendar layout exercising every colour, all fonts and
// Vietnamese text. Static sample data only. Plain C: the same function runs
// on the ESP32 (gfx_demo app) and on the host (prototype/host_test), so the
// host-rendered .bin is exactly what the panel receives.
void demo_screen_draw(uint8_t frame[HICHI_GFX_FRAME_BYTES]);

// The stock upload test pattern: black/white/yellow/red quadrants, white L in
// the black quadrant (reverse-engineering/display-test-pattern.png).
void demo_test_pattern_draw(uint8_t frame[HICHI_GFX_FRAME_BYTES]);
