#pragma once

// Decides whether a frame needs a panel refresh and keeps the last-good record
// consistent. Plain C so the ordering can be tested on a host.
//
// Invariant: a stored record always describes what is physically on the panel.
// The record is invalidated (and committed) before the panel is touched and is
// written only after the whole update cycle succeeded. An interrupted update
// therefore forces a refresh on the next attempt, even with the old frame.
//
// Panel care (reverse-engineering/PANEL-RESEARCH.md, GDEY042F51 spec):
//   - An unchanged frame is still refreshed once its record is max_age_s old
//     ("refresh every 24 hours" to avoid ghosting / image sticking), or when
//     the age cannot be trusted: the clock went backwards, or the record is
//     from an earlier clock run (written before a reset).
//   - With a known ambient temperature outside 0..40 C (rated operating range)
//     no refresh is attempted; the panel and the record are left untouched.

#include <stdbool.h>
#include <stdint.h>

enum {
    HICHI_FRAME_DIGEST_BYTES = 32,
    HICHI_PANEL_MIN_C = 0,
    HICHI_PANEL_MAX_C = 40,
};

typedef struct {
    uint8_t digest[HICHI_FRAME_DIGEST_BYTES];
    int64_t time_s;      // clock value when the frame was shown
    uint32_t clock_run;  // policy clock_run that time_s was read on
} hichi_frame_record_t;

typedef enum {
    HICHI_CACHE_MISSING,  // no record
    HICHI_CACHE_PRESENT,  // usable record
    HICHI_CACHE_INVALID,  // record exists but is unusable (old format, wrong size)
} hichi_cache_state_t;

typedef enum {
    HICHI_FRAME_REFRESHED,
    HICHI_FRAME_UNCHANGED,              // identical and recent: panel untouched
    HICHI_FRAME_DEFERRED_TEMPERATURE,   // outside 0..40 C: panel untouched
} hichi_frame_outcome_t;

typedef struct {
    // Refresh even if unchanged and leave the record invalid afterwards
    // (diagnostics whose final panel content differs from frame).
    bool force;
    // Seconds on a clock that keeps running across deep sleep.
    int64_t now_s;
    // Identifies the current unbroken run of the now_s clock. The caller keeps
    // it in storage that lives exactly as long as the clock (RTC memory across
    // deep sleep) and that is 0 after any other reset. A 0 is replaced by a
    // value that differs from the stored record's, so a record written before
    // the reset counts as expired even if the restarted clock reads the same.
    // Only records from the same run can be fresh; NULL means none are.
    uint32_t *clock_run;
    // Maximum age of an unchanged frame before it is refreshed again.
    // 0 disables the age rule.
    uint32_t max_age_s;
    bool temperature_known;
    float temperature_c;
} hichi_frame_policy_t;

// Callbacks return 0 on success; any other value is passed back to the caller.
typedef struct {
    void *ctx;
    int (*digest)(void *ctx, const uint8_t *frame, uint8_t out[HICHI_FRAME_DIGEST_BYTES]);
    int (*load)(void *ctx, hichi_frame_record_t *out, hichi_cache_state_t *state);
    int (*invalidate)(void *ctx);
    int (*store)(void *ctx, const hichi_frame_record_t *record);
    int (*refresh)(void *ctx, const uint8_t *frame);
} hichi_frame_update_ops_t;

int hichi_frame_update(const hichi_frame_update_ops_t *ops, const uint8_t *frame,
                       const hichi_frame_policy_t *policy, hichi_frame_outcome_t *outcome);

// True when temperature is known and outside the rated range.
bool hichi_frame_temperature_blocks(const hichi_frame_policy_t *policy);
