// Runs the real ESP32 layer of hichi_display (hichi_display.c, epd_bus_esp32.c)
// against fake_idf.c and checks the pin-level trace, SPI setup, the NVS record
// and the panel-care policy (24 h maximum age, temperature gate).
// Usage: test_esp32_layer <trace-output>

#include <stdio.h>
#include <string.h>

#include "check.h"
#include "fake_idf.h"
#include "hichi_display.h"

int check_failures;

static uint8_t frame[HICHI_DISPLAY_FRAME_BYTES];

static hichi_display_outcome_t update(const hichi_display_options_t *options, esp_err_t expect)
{
    hichi_display_outcome_t outcome = (hichi_display_outcome_t)-1;
    fake_idf_reset();
    CHECK_EQ_INT(hichi_display_update(frame, sizeof(frame), options, &outcome), expect);
    CHECK_EQ_INT(fake.violations, 0);
    return outcome;
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: %s <trace-output>\n", argv[0]);
        return 2;
    }
    for (size_t i = 0; i < sizeof(frame); ++i) {
        frame[i] = (uint8_t)(i * 29u + (i >> 7));
    }
    fake.busy_polls = 5;
    fake.expected_frame = frame;
    fake.now_s = 1000;

    // Records from earlier prototypes cannot prove their clock run: v1 (digest
    // only) and v2 (digest + time). Both are erased by the first update.
    static const uint8_t legacy[40] = {1};
    fake.nvs[0] = (fake_nvs_entry_t){.used = 1, .key = "frame_sha256_v1", .len = 32};
    memcpy(fake.nvs[0].data, legacy, 32);
    fake.nvs[1] = (fake_nvs_entry_t){.used = 1, .key = "frame_v2", .len = 40};
    memcpy(fake.nvs[1].data, legacy, 40);

    // First update: full cycle, legacy records erased, v3 record (digest +
    // time + clock run) stored.
    bool refreshed = false;
    fake_idf_reset();
    CHECK_EQ_INT(hichi_display_show(frame, sizeof(frame), &refreshed), ESP_OK);
    CHECK(refreshed);
    CHECK_EQ_INT(fake.violations, 0);
    CHECK_EQ_INT(fake.bus_frees, 1);
    CHECK_EQ_INT(fake.nvs_writes, 1);
    CHECK(!fake_nvs_has("frame_sha256_v1"));
    CHECK(!fake_nvs_has("frame_v2"));
    CHECK(fake_nvs_has("frame_v3"));
    CHECK(fake.max_transfer > 0 && fake.max_transfer <= 4096);
    FILE *out = fopen(argv[1], "w");
    CHECK(out != NULL);
    if (out != NULL) {
        fputs(fake_idf_trace(), out);
        fclose(out);
    }

    // Same frame within 24 h: no pin activity at all.
    fake.now_s += 24 * 3600 - 1;
    CHECK_EQ_INT(update(NULL, ESP_OK), HICHI_DISPLAY_UNCHANGED);
    CHECK_EQ_INT(strlen(fake_idf_trace()), 0);
    CHECK_EQ_INT(fake.bus_frees, 0);

    // Same frame at 24 h: refreshed again, new time stored.
    fake.now_s += 1;
    CHECK_EQ_INT(update(NULL, ESP_OK), HICHI_DISPLAY_REFRESHED);
    CHECK_EQ_INT(fake.nvs_writes, 1);
    CHECK_EQ_INT(update(NULL, ESP_OK), HICHI_DISPLAY_UNCHANGED);

    // Reset, and the restarted clock reads the stored stamp again (seen on
    // hardware with a never-set clock): the record is from an earlier clock
    // run, so the frame is refreshed. Later calls in the new run skip.
    fake_idf_power_cycle();
    CHECK_EQ_INT(update(NULL, ESP_OK), HICHI_DISPLAY_REFRESHED);
    CHECK_EQ_INT(update(NULL, ESP_OK), HICHI_DISPLAY_UNCHANGED);

    // Clock set back within one run: age unknown, refresh.
    fake.now_s = 5;
    CHECK_EQ_INT(update(NULL, ESP_OK), HICHI_DISPLAY_REFRESHED);

    // A custom maximum age.
    const hichi_display_options_t hourly = {.max_age_s = 3600};
    fake.now_s += 3599;
    CHECK_EQ_INT(update(&hourly, ESP_OK), HICHI_DISPLAY_UNCHANGED);
    fake.now_s += 1;
    CHECK_EQ_INT(update(&hourly, ESP_OK), HICHI_DISPLAY_REFRESHED);

    // Temperature gate: a changed frame is deferred outside 0..40 C without
    // touching the panel or the record; inside the range it refreshes.
    frame[100] ^= 0x55;
    const hichi_display_options_t cold = {.temperature_known = true, .temperature_c = -0.5f};
    const hichi_display_options_t hot = {.temperature_known = true, .temperature_c = 40.5f};
    const hichi_display_options_t edge = {.temperature_known = true, .temperature_c = 40.0f};
    CHECK_EQ_INT(update(&cold, ESP_OK), HICHI_DISPLAY_DEFERRED_TEMPERATURE);
    CHECK_EQ_INT(strlen(fake_idf_trace()), 0);
    CHECK_EQ_INT(fake.nvs_writes, 0);
    CHECK(fake_nvs_has("frame_v3"));
    CHECK_EQ_INT(update(&hot, ESP_OK), HICHI_DISPLAY_DEFERRED_TEMPERATURE);
    CHECK_EQ_INT(update(&edge, ESP_OK), HICHI_DISPLAY_REFRESHED);
    // An unchanged, fresh frame stays unchanged even when it is cold.
    CHECK_EQ_INT(update(&cold, ESP_OK), HICHI_DISPLAY_UNCHANGED);

    // Frame-rate experiment: one full update with only 0x30 changed; the
    // record is invalidated so the next normal update refreshes at the
    // default 75 Hz.
    CHECK_EQ_INT(update(NULL, ESP_OK), HICHI_DISPLAY_UNCHANGED);
    fake_idf_reset();
    CHECK_EQ_INT(hichi_display_frame_rate_test(frame, sizeof(frame), 0x04), ESP_OK);
    CHECK_EQ_INT(fake.violations, 0);
    CHECK(strstr(fake_idf_trace(), "command 0x30\ndata 04\ncommand 0x41\n") != NULL);
    CHECK(strstr(fake_idf_trace(), "command 0x07\ndata a5\n") != NULL);
    CHECK(!fake_nvs_has("frame_v3"));
    CHECK_EQ_INT(update(NULL, ESP_OK), HICHI_DISPLAY_REFRESHED);
    CHECK(strstr(fake_idf_trace(), "command 0x30\ndata 04\ncommand 0x41\n") != NULL);
    // Outside FR[2:0]: rejected before any I/O.
    fake_idf_reset();
    CHECK_EQ_INT(hichi_display_frame_rate_test(frame, sizeof(frame), 0x08), ESP_ERR_INVALID_ARG);
    CHECK_EQ_INT(strlen(fake_idf_trace()), 0);

    // Wrong size is rejected before any I/O.
    fake_idf_reset();
    CHECK_EQ_INT(hichi_display_show(frame, sizeof(frame) - 1, &refreshed), ESP_ERR_INVALID_ARG);
    CHECK_EQ_INT(strlen(fake_idf_trace()), 0);

    // BUSY stuck low: timeout error, bus released, record left invalid.
    fake.busy_polls = 1000000;
    frame[0] ^= 0xff;
    fake_idf_reset();
    CHECK_EQ_INT(hichi_display_show(frame, sizeof(frame), &refreshed), ESP_ERR_TIMEOUT);
    CHECK(!refreshed);
    CHECK_EQ_INT(fake.bus_frees, 1);
    CHECK(!fake_nvs_has("frame_v3"));
    CHECK_EQ_INT(fake.violations, 0);

    if (check_failures != 0) {
        fprintf(stderr, "test_esp32_layer: %d check(s) failed\n", check_failures);
        return 1;
    }
    printf("test_esp32_layer: all checks passed\n");
    return 0;
}
