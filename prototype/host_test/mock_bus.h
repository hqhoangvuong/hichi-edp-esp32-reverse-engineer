#pragma once

// Records every bus event as one canonical text line, so a trace can be
// compared with reverse-engineering/display-init-sequence.json.
//
//   gpio <pin> <level>        RESET is pin 7, board enable is pin 3
//   delay <ms>
//   command 0x<hh>
//   data <hh> <hh> ...        consecutive single-byte data writes
//   stream <n> fill=<hh>      one CS-framed stream of n identical bytes
//   stream <n> frame          stream equal to the expected frame
//   stream <n> other
//   wait_busy                 1 ms pre-sample delay + poll loop, collapsed

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "hichi_epd.h"

typedef struct {
    hichi_epd_bus_t bus;
    char *trace;
    size_t length, capacity;
    int64_t clock_us;
    // Polls returning busy before release, per wait.
    unsigned busy_polls;
    bool busy_forever;
    // Number of the bus call (1-based) that fails; 0 = never.
    unsigned fail_at_call;
    unsigned calls;
    const uint8_t *expected_frame;
    // Stream state.
    bool streaming;
    size_t stream_count;
    bool stream_uniform;
    uint8_t stream_first;
    bool stream_matches_frame;
    // Busy wait state.
    bool in_wait;
    unsigned polls_left;
    bool pre_delay_missing;
    unsigned timeouts_reported;
    bool cs_released;
} mock_bus_t;

void mock_bus_init(mock_bus_t *mock);
void mock_bus_free(mock_bus_t *mock);
