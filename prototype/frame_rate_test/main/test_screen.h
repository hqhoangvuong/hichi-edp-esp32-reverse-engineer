#pragma once

#include <stdint.h>

#include "hichi_gfx.h"

// Test image for one step of the frame-rate experiment: a large rate label
// (it changes every step, so ghosting of the previous label shows), solid
// black/white/yellow/red fields, and fine text in each ink. Plain C, so the
// host can render it too.
void test_screen_draw(uint8_t frame[HICHI_GFX_FRAME_BYTES], const char *hz, int step, int steps,
                      uint8_t pll);
