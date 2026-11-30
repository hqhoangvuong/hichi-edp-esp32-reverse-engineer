// Host tests for the panel protocol layer (epd_panel.c) and the frame cache
// decision (frame_update.c). Usage: test_panel <cold-cycle-trace-output>
// The written trace is compared with the evidence JSON by
// tools/check_epd_trace.py.

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "frame_update.h"
#include "hichi_epd.h"
#include "mock_bus.h"

int check_failures;

static uint8_t frame[HICHI_EPD_FRAME_BYTES];

static void make_frame(void)
{
    // Asymmetric content so a stream matching it cannot be a fill.
    for (size_t i = 0; i < sizeof(frame); ++i) {
        frame[i] = (uint8_t)(i * 37u + (i / 100u));
    }
}

static size_t count_lines(const char *trace, const char *line)
{
    size_t count = 0;
    const size_t n = strlen(line);
    for (const char *p = trace; p != NULL && *p != '\0';) {
        const char *end = strchr(p, '\n');
        const size_t len = end != NULL ? (size_t)(end - p) : strlen(p);
        if (len == n && strncmp(p, line, n) == 0) {
            ++count;
        }
        p = end != NULL ? end + 1 : NULL;
    }
    return count;
}

static bool starts_with(const char *text, const char *prefix)
{
    return text != NULL && strncmp(text, prefix, strlen(prefix)) == 0;
}

static const char *after(const char *trace, const char *needle)
{
    const char *at = strstr(trace, needle);
    return at != NULL ? at + strlen(needle) : NULL;
}

static void test_cold_cycle(const char *trace_path)
{
    mock_bus_t mock;
    mock_bus_init(&mock);
    mock.expected_frame = frame;
    hichi_epd_t panel;
    hichi_epd_init(&panel, &mock.bus);
    CHECK_EQ_INT(hichi_epd_update_cycle(&panel, frame), HICHI_EPD_OK);
    CHECK(!mock.pre_delay_missing);
    CHECK(mock.cs_released);
    CHECK(panel.hibernating);
    CHECK(!panel.powered);
    CHECK(!panel.initialized);
    CHECK(!panel.initial_write);
    CHECK_EQ_INT(count_lines(mock.trace, "stream 30000 frame"), 1);
    CHECK_EQ_INT(count_lines(mock.trace, "stream 30000 fill=55"), 1);
    CHECK_EQ_INT(count_lines(mock.trace, "wait_busy"), 4);
    FILE *out = fopen(trace_path, "w");
    CHECK(out != NULL);
    if (out != NULL) {
        fputs(mock.trace, out);
        fclose(out);
    }
    mock_bus_free(&mock);
}

static void test_wake_after_hibernate(void)
{
    mock_bus_t mock;
    mock_bus_init(&mock);
    mock.expected_frame = frame;
    hichi_epd_t panel;
    hichi_epd_init(&panel, &mock.bus);
    CHECK_EQ_INT(hichi_epd_update_cycle(&panel, frame), HICHI_EPD_OK);
    const size_t first = mock.length;
    // Second write on the same panel object without begin: the hibernation
    // flag must force the 20/2/2 reset, and no initial white fill is repeated.
    CHECK_EQ_INT(hichi_epd_write_window(&panel, frame, HICHI_EPD_ROW_BYTES, 0, 0,
                                        HICHI_EPD_WIDTH, HICHI_EPD_HEIGHT), HICHI_EPD_OK);
    const char *second = mock.trace + first;
    CHECK(starts_with(second, "gpio 7 1\ndelay 20\ngpio 7 0\ndelay 2\ngpio 7 1\ndelay 2\nwait_busy\n"
                          "command 0x00\n"));
    CHECK_EQ_INT(count_lines(second, "stream 30000 fill=55"), 0);
    CHECK_EQ_INT(count_lines(second, "command 0x04"), 1);
    CHECK(!panel.hibernating);
    CHECK(panel.powered);
    mock_bus_free(&mock);
}

static void test_reinit_without_reset(void)
{
    mock_bus_t mock;
    mock_bus_init(&mock);
    hichi_epd_t panel;
    hichi_epd_init(&panel, &mock.bus);
    CHECK_EQ_INT(hichi_epd_begin(&panel), HICHI_EPD_OK);
    CHECK_EQ_INT(hichi_epd_write_window(&panel, frame, HICHI_EPD_ROW_BYTES, 0, 0,
                                        HICHI_EPD_WIDTH, HICHI_EPD_HEIGHT), HICHI_EPD_OK);
    CHECK_EQ_INT(hichi_epd_refresh_full(&panel), HICHI_EPD_OK);
    const size_t mark = mock.length;
    // While powered and awake, the next write re-sends registers only:
    // no reset, no power-on, no white fill (stock flags after a refresh).
    uint8_t region[10 * 40];
    memset(region, 0xff, sizeof(region));
    CHECK_EQ_INT(hichi_epd_write_window(&panel, region, 10, 240, 32, 40, 40), HICHI_EPD_OK);
    CHECK_EQ_INT(hichi_epd_refresh_window(&panel, 240, 32, 40, 40), HICHI_EPD_OK);
    const char *tail = mock.trace + mark;
    CHECK(starts_with(tail, "command 0x00\ndata 0f 09\n"));
    CHECK_EQ_INT(count_lines(tail, "gpio 7 0"), 0);
    CHECK_EQ_INT(count_lines(tail, "command 0x04"), 0);
    CHECK_EQ_INT(count_lines(tail, "stream 400 fill=ff"), 1);
    // Window x 240..279, y 32..71, then partial refresh flag 0x97.
    CHECK_EQ_INT(count_lines(tail, "data 00 f0 01 17 00 20 00 47 01"), 2);
    const char *vcom = after(tail, "stream 400 fill=ff\ndelay 1\ncommand 0x83\n"
                                   "data 00 f0 01 17 00 20 00 47 01\ncommand 0x50\n");
    CHECK(vcom != NULL && starts_with(vcom, "data 97\ncommand 0x12\ndata 00\ndelay 1\nwait_busy\n"));
    mock_bus_free(&mock);
}

static void test_full_window_refresh_is_not_partial(void)
{
    mock_bus_t mock;
    mock_bus_init(&mock);
    hichi_epd_t panel;
    hichi_epd_init(&panel, &mock.bus);
    CHECK_EQ_INT(hichi_epd_refresh_window(&panel, 0, 0, 400, 300), HICHI_EPD_OK);
    CHECK_EQ_INT(count_lines(mock.trace, "data 37"), 1);
    CHECK_EQ_INT(count_lines(mock.trace, "data 97"), 0);
    mock_bus_free(&mock);
}

static void test_busy_timeout_stops(void)
{
    mock_bus_t mock;
    mock_bus_init(&mock);
    mock.busy_forever = true;
    hichi_epd_t panel;
    hichi_epd_init(&panel, &mock.bus);
    CHECK_EQ_INT(hichi_epd_update_cycle(&panel, frame), HICHI_EPD_ERR_TIMEOUT);
    CHECK_EQ_INT(mock.timeouts_reported, 1);
    // Timeout after at least 50 s of simulated polling, plus the reset delays.
    CHECK(mock.clock_us >= 50000000LL);
    CHECK(mock.clock_us < 50000000LL + 200000LL);
    // The first wait is after the register-init reset; nothing follows it.
    const size_t len = strlen(mock.trace);
    CHECK(len >= 10 && strcmp(mock.trace + len - 10, "wait_busy\n") == 0);
    CHECK_EQ_INT(count_lines(mock.trace, "command 0x00"), 0);
    mock_bus_free(&mock);
}

static void test_invalid_arguments_touch_nothing(void)
{
    mock_bus_t mock;
    mock_bus_init(&mock);
    hichi_epd_t panel;
    hichi_epd_init(&panel, &mock.bus);
    const struct { unsigned x, y, w, h; size_t stride; } bad[] = {
        {1, 0, 4, 1, 1}, {0, 0, 3, 1, 1}, {0, 0, 0, 1, 1}, {0, 0, 4, 0, 1},
        {400, 0, 4, 1, 1}, {396, 0, 8, 1, 2}, {0, 300, 4, 1, 1}, {0, 299, 4, 2, 1},
        {0, 0, 8, 1, 1},
    };
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); ++i) {
        CHECK_EQ_INT(hichi_epd_write_window(&panel, frame, bad[i].stride, bad[i].x, bad[i].y,
                                            bad[i].w, bad[i].h), HICHI_EPD_ERR_ARG);
        CHECK_EQ_INT(hichi_epd_refresh_window(&panel, bad[i].x, bad[i].y, bad[i].w, bad[i].h),
                     bad[i].stride < bad[i].w / 4 ? HICHI_EPD_OK : HICHI_EPD_ERR_ARG);
        mock.length = 0;
    }
    CHECK_EQ_INT(hichi_epd_write_window(&panel, NULL, 100, 0, 0, 4, 1), HICHI_EPD_ERR_ARG);
    CHECK_EQ_INT(hichi_epd_update_cycle(&panel, NULL), HICHI_EPD_ERR_ARG);
    CHECK_EQ_INT(mock.length, 0);
    mock_bus_free(&mock);
}

static void test_bus_error_releases_cs_and_stops(void)
{
    // Find the bus call index of a write in the middle of the frame stream.
    mock_bus_t probe;
    mock_bus_init(&probe);
    probe.expected_frame = frame;
    hichi_epd_t panel;
    hichi_epd_init(&panel, &probe.bus);
    CHECK_EQ_INT(hichi_epd_update_cycle(&panel, frame), HICHI_EPD_OK);
    const unsigned total = probe.calls;
    mock_bus_free(&probe);

    for (unsigned fail = 1; fail <= total; ++fail) {
        mock_bus_t mock;
        mock_bus_init(&mock);
        mock.fail_at_call = fail;
        hichi_epd_init(&panel, &mock.bus);
        CHECK_EQ_INT(hichi_epd_update_cycle(&panel, frame), HICHI_EPD_ERR_IO);
        CHECK(mock.cs_released);
        // No bus call may follow the failed one, except closing the stream.
        CHECK(mock.calls == fail || (mock.calls == fail + 1 && !mock.streaming));
        mock_bus_free(&mock);
    }
}

// ---- frame cache decision ----

typedef struct {
    char log[256];
    hichi_frame_record_t stored;
    hichi_cache_state_t state;
    int fail_refresh;
} cache_fake_t;

static void note(cache_fake_t *fake, const char *event)
{
    strncat(fake->log, event, sizeof(fake->log) - strlen(fake->log) - 1);
}

static int f_digest(void *ctx, const uint8_t *data, uint8_t out[HICHI_FRAME_DIGEST_BYTES])
{
    (void)ctx;
    memset(out, 0, HICHI_FRAME_DIGEST_BYTES);
    for (size_t i = 0; i < HICHI_EPD_FRAME_BYTES; ++i) {
        out[i % HICHI_FRAME_DIGEST_BYTES] ^= data[i];
        out[(i * 7) % HICHI_FRAME_DIGEST_BYTES] += data[i];
    }
    return 0;
}

static int f_load(void *ctx, hichi_frame_record_t *out, hichi_cache_state_t *state)
{
    cache_fake_t *fake = ctx;
    note(fake, "load ");
    *out = fake->stored;
    *state = fake->state;
    return 0;
}

static int f_invalidate(void *ctx)
{
    cache_fake_t *fake = ctx;
    note(fake, "invalidate ");
    fake->state = HICHI_CACHE_MISSING;
    return 0;
}

static int f_store(void *ctx, const hichi_frame_record_t *record)
{
    cache_fake_t *fake = ctx;
    note(fake, "store ");
    fake->stored = *record;
    fake->state = HICHI_CACHE_PRESENT;
    return 0;
}

static int f_refresh(void *ctx, const uint8_t *data)
{
    (void)data;
    cache_fake_t *fake = ctx;
    note(fake, "refresh ");
    return fake->fail_refresh;
}

static int update(cache_fake_t *fake, const uint8_t *data, const hichi_frame_policy_t *policy,
                  hichi_frame_outcome_t *outcome)
{
    const hichi_frame_update_ops_t ops = {
        .ctx = fake, .digest = f_digest, .load = f_load, .invalidate = f_invalidate,
        .store = f_store, .refresh = f_refresh,
    };
    fake->log[0] = '\0';
    return hichi_frame_update(&ops, data, policy, outcome);
}

static void test_frame_cache(void)
{
    static uint8_t other[HICHI_EPD_FRAME_BYTES];
    memcpy(other, frame, sizeof(other));
    other[12345] ^= 0x40;
    cache_fake_t fake = {.state = HICHI_CACHE_MISSING};
    uint32_t run = 0;
    hichi_frame_policy_t policy = {.now_s = 100, .max_age_s = 86400, .clock_run = &run};
    hichi_frame_outcome_t outcome;

    CHECK_EQ_INT(update(&fake, frame, &policy, &outcome), 0);
    CHECK_EQ_INT(outcome, HICHI_FRAME_REFRESHED);
    CHECK(strcmp(fake.log, "load refresh store ") == 0);
    CHECK_EQ_INT(fake.stored.time_s, 100);

    CHECK_EQ_INT(update(&fake, frame, &policy, &outcome), 0);
    CHECK_EQ_INT(outcome, HICHI_FRAME_UNCHANGED);
    CHECK(strcmp(fake.log, "load ") == 0);

    // Changed frame: invalidate is committed before the panel is touched.
    CHECK_EQ_INT(update(&fake, other, &policy, &outcome), 0);
    CHECK_EQ_INT(outcome, HICHI_FRAME_REFRESHED);
    CHECK(strcmp(fake.log, "load invalidate refresh store ") == 0);

    // Failed refresh leaves the cache invalid; retrying the old frame refreshes.
    fake.fail_refresh = 7;
    CHECK_EQ_INT(update(&fake, frame, &policy, &outcome), 7);
    CHECK(strcmp(fake.log, "load invalidate refresh ") == 0);
    CHECK(fake.state == HICHI_CACHE_MISSING);
    fake.fail_refresh = 0;
    CHECK_EQ_INT(update(&fake, other, &policy, &outcome), 0);
    CHECK_EQ_INT(outcome, HICHI_FRAME_REFRESHED);
    CHECK(strcmp(fake.log, "load refresh store ") == 0);

    // Unusable record is erased before refreshing.
    fake.state = HICHI_CACHE_INVALID;
    CHECK_EQ_INT(update(&fake, other, &policy, &outcome), 0);
    CHECK(strcmp(fake.log, "load invalidate refresh store ") == 0);

    // Age rule: fresh until max_age_s, refreshed at max_age_s, and refreshed
    // when the clock went backwards.
    policy.now_s = 100 + 86399;
    CHECK_EQ_INT(update(&fake, other, &policy, &outcome), 0);
    CHECK_EQ_INT(outcome, HICHI_FRAME_UNCHANGED);
    policy.now_s = 100 + 86400;
    CHECK_EQ_INT(update(&fake, other, &policy, &outcome), 0);
    CHECK_EQ_INT(outcome, HICHI_FRAME_REFRESHED);
    CHECK(strcmp(fake.log, "load invalidate refresh store ") == 0);
    CHECK_EQ_INT(fake.stored.time_s, 100 + 86400);
    policy.now_s = 3;
    CHECK_EQ_INT(update(&fake, other, &policy, &outcome), 0);
    CHECK_EQ_INT(outcome, HICHI_FRAME_REFRESHED);
    policy.max_age_s = 0;  // age rule disabled
    policy.now_s = 1000000000;
    CHECK_EQ_INT(update(&fake, other, &policy, &outcome), 0);
    CHECK_EQ_INT(outcome, HICHI_FRAME_UNCHANGED);
    policy.max_age_s = 86400;
    policy.now_s = 10;  // record from now_s = 3 is fresh again

    // Temperature gate: deferred refresh touches nothing; boundaries pass;
    // unknown or NaN temperature does not block.
    const float blocked[] = {-0.1f, 40.1f, -30.0f, 85.0f};
    const float allowed[] = {0.0f, 40.0f, 25.0f};
    for (size_t i = 0; i < sizeof(blocked) / sizeof(blocked[0]); ++i) {
        policy.temperature_known = true;
        policy.temperature_c = blocked[i];
        CHECK_EQ_INT(update(&fake, frame, &policy, &outcome), 0);
        CHECK_EQ_INT(outcome, HICHI_FRAME_DEFERRED_TEMPERATURE);
        CHECK(strcmp(fake.log, "load ") == 0);
        CHECK(fake.state == HICHI_CACHE_PRESENT);
    }
    // The fresh, unchanged frame is reported unchanged even when cold.
    CHECK_EQ_INT(update(&fake, other, &policy, &outcome), 0);
    CHECK_EQ_INT(outcome, HICHI_FRAME_UNCHANGED);
    for (size_t i = 0; i < sizeof(allowed) / sizeof(allowed[0]); ++i) {
        policy.temperature_c = allowed[i];
        CHECK_EQ_INT(update(&fake, i % 2 ? other : frame, &policy, &outcome), 0);
        CHECK_EQ_INT(outcome, HICHI_FRAME_REFRESHED);
    }
    policy.temperature_c = 0.0f / 0.0f;
    CHECK(!hichi_frame_temperature_blocks(&policy));
    policy.temperature_known = false;
    policy.temperature_c = -40.0f;
    CHECK(!hichi_frame_temperature_blocks(&policy));

    // Forced (diagnostic) update never stores and always invalidates, but
    // still respects the temperature gate.
    CHECK_EQ_INT(update(&fake, other, &(hichi_frame_policy_t){.force = true, .now_s = 5}, &outcome), 0);
    CHECK_EQ_INT(outcome, HICHI_FRAME_REFRESHED);
    CHECK(strcmp(fake.log, "load invalidate refresh ") == 0);
    CHECK(fake.state == HICHI_CACHE_MISSING);
    CHECK_EQ_INT(update(&fake, other, &(hichi_frame_policy_t){
        .force = true, .temperature_known = true, .temperature_c = 50.0f}, &outcome), 0);
    CHECK_EQ_INT(outcome, HICHI_FRAME_DEFERRED_TEMPERATURE);
}

static void test_clock_restart_expires_record(void)
{
    // Hardware, 2026-11-30: after a watchdog reset the never-set clock read
    // 3 s again, equal to the stored stamp, and the frame was wrongly kept.
    cache_fake_t fake = {.state = HICHI_CACHE_MISSING};
    uint32_t run = 0;  // RTC memory right after a reset
    hichi_frame_policy_t policy = {.now_s = 3, .max_age_s = 86400, .clock_run = &run};
    hichi_frame_outcome_t outcome;

    CHECK_EQ_INT(update(&fake, frame, &policy, &outcome), 0);
    CHECK_EQ_INT(outcome, HICHI_FRAME_REFRESHED);
    CHECK(run != 0);
    CHECK_EQ_INT(fake.stored.clock_run, run);
    // Same run (a later call, or a deep-sleep wake): fresh.
    policy.now_s = 603;
    CHECK_EQ_INT(update(&fake, frame, &policy, &outcome), 0);
    CHECK_EQ_INT(outcome, HICHI_FRAME_UNCHANGED);

    // Reset: the run returns to 0 and the clock reads the stamp again.
    const uint32_t before = run;
    run = 0;
    policy.now_s = 3;
    CHECK_EQ_INT(update(&fake, frame, &policy, &outcome), 0);
    CHECK_EQ_INT(outcome, HICHI_FRAME_REFRESHED);
    CHECK(strcmp(fake.log, "load invalidate refresh store ") == 0);
    CHECK(run != 0 && run != before);
    CHECK_EQ_INT(fake.stored.clock_run, run);

    // The new run never equals the record's, also at wrap-around, and is never 0.
    fake.stored.clock_run = UINT32_MAX;
    run = 0;
    CHECK_EQ_INT(update(&fake, frame, &policy, &outcome), 0);
    CHECK_EQ_INT(outcome, HICHI_FRAME_REFRESHED);
    CHECK_EQ_INT(run, 1);

    // Without a clock run no record can prove its age.
    policy.clock_run = NULL;
    for (int i = 0; i < 2; ++i) {
        CHECK_EQ_INT(update(&fake, frame, &policy, &outcome), 0);
        CHECK_EQ_INT(outcome, HICHI_FRAME_REFRESHED);
    }
}

static void test_pll_override(void)
{
    // Frame-rate experiment (PANEL-RESEARCH.md, Faster refresh): only the
    // 0x30 byte changes, at its stock position.
    mock_bus_t mock;
    hichi_epd_t panel;

    // Default: 75 Hz (owner decision 2026-12-01), not the stock 50 Hz.
    mock_bus_init(&mock);
    hichi_epd_init(&panel, &mock.bus);
    CHECK_EQ_INT(hichi_epd_update_cycle(&panel, frame), HICHI_EPD_OK);
    CHECK(strstr(mock.trace, "data 26 26 26\ncommand 0x30\ndata 04\ncommand 0x41\n") != NULL);
    mock_bus_free(&mock);

    mock_bus_init(&mock);
    hichi_epd_init(&panel, &mock.bus);
    panel.pll = 0x03;
    CHECK_EQ_INT(hichi_epd_update_cycle(&panel, frame), HICHI_EPD_OK);
    CHECK(strstr(mock.trace, "data 26 26 26\ncommand 0x30\ndata 03\ncommand 0x41\n") != NULL);
    CHECK(strstr(mock.trace, "command 0x30\ndata 02\n") == NULL);
    mock_bus_free(&mock);

    // Only FR[2:0] is accepted; the dynamic-frame-rate bit and above are
    // rejected before the bus is touched.
    mock_bus_init(&mock);
    hichi_epd_init(&panel, &mock.bus);
    panel.pll = 0x08;
    CHECK_EQ_INT(hichi_epd_update_cycle(&panel, frame), HICHI_EPD_ERR_ARG);
    CHECK(mock.trace == NULL || mock.trace[0] == '\0');
    mock_bus_free(&mock);
}

static void test_sleep_settle_delay(void)
{
    // Vendor reference: >= 100 ms between power-off completion and deep sleep.
    mock_bus_t mock;
    mock_bus_init(&mock);
    hichi_epd_t panel;
    hichi_epd_init(&panel, &mock.bus);
    CHECK_EQ_INT(hichi_epd_update_cycle(&panel, frame), HICHI_EPD_OK);
    CHECK(strstr(mock.trace, "command 0x02\ndata 00\nwait_busy\ndelay 100\ncommand 0x07\ndata a5\n")
          != NULL);
    mock_bus_free(&mock);
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: %s <trace-output>\n", argv[0]);
        return 2;
    }
    make_frame();
    test_cold_cycle(argv[1]);
    test_wake_after_hibernate();
    test_reinit_without_reset();
    test_full_window_refresh_is_not_partial();
    test_busy_timeout_stops();
    test_invalid_arguments_touch_nothing();
    test_bus_error_releases_cs_and_stops();
    test_frame_cache();
    test_clock_restart_expires_record();
    test_pll_override();
    test_sleep_settle_delay();
    if (check_failures != 0) {
        fprintf(stderr, "test_panel: %d check(s) failed\n", check_failures);
        return 1;
    }
    printf("test_panel: all checks passed\n");
    return 0;
}
