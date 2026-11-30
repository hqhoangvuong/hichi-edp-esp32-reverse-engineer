#include "frame_update.h"

#include <string.h>

#define TRY(expression) do { \
    const int error_ = (expression); \
    if (error_ != 0) { \
        return error_; \
    } \
} while (0)

bool hichi_frame_temperature_blocks(const hichi_frame_policy_t *policy)
{
    // A NaN reading compares false both ways and is treated as unknown.
    return policy->temperature_known &&
           (policy->temperature_c < HICHI_PANEL_MIN_C || policy->temperature_c > HICHI_PANEL_MAX_C);
}

static bool still_fresh(const hichi_frame_policy_t *policy, int64_t shown_s)
{
    if (policy->max_age_s == 0) {
        return true;
    }
    const int64_t age = policy->now_s - shown_s;
    // A negative age means the clock restarted or was set back: the age is
    // unknown, so refresh rather than risk exceeding the limit.
    return age >= 0 && age < (int64_t)policy->max_age_s;
}

int hichi_frame_update(const hichi_frame_update_ops_t *ops, const uint8_t *frame,
                       const hichi_frame_policy_t *policy, hichi_frame_outcome_t *outcome)
{
    *outcome = HICHI_FRAME_UNCHANGED;
    hichi_frame_record_t current = {.time_s = policy->now_s};
    hichi_frame_record_t previous;
    hichi_cache_state_t state;
    TRY(ops->load(ops->ctx, &previous, &state));
    if (policy->clock_run != NULL) {
        if (*policy->clock_run == 0) {
            // First update since a reset: the clock may have restarted, so
            // start a run that differs from the record's (and is never 0).
            const uint32_t next = state == HICHI_CACHE_PRESENT ? previous.clock_run + 1u : 1u;
            *policy->clock_run = next != 0 ? next : 1u;
        }
        current.clock_run = *policy->clock_run;
    }
    if (!policy->force) {
        TRY(ops->digest(ops->ctx, frame, current.digest));
        if (state == HICHI_CACHE_PRESENT && current.clock_run != 0 &&
            previous.clock_run == current.clock_run &&
            memcmp(current.digest, previous.digest, sizeof(current.digest)) == 0 &&
            still_fresh(policy, previous.time_s)) {
            return 0;
        }
    }
    if (hichi_frame_temperature_blocks(policy)) {
        // Nothing has been touched: the record still describes the panel.
        *outcome = HICHI_FRAME_DEFERRED_TEMPERATURE;
        return 0;
    }
    if (state != HICHI_CACHE_MISSING) {
        TRY(ops->invalidate(ops->ctx));
    }
    TRY(ops->refresh(ops->ctx, frame));
    *outcome = HICHI_FRAME_REFRESHED;
    if (!policy->force) {
        TRY(ops->store(ops->ctx, &current));
    }
    return 0;
}
