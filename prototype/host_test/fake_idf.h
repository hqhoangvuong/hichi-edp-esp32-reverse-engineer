#pragma once

#include <stddef.h>
#include <stdint.h>

enum { FAKE_NVS_ENTRIES = 4 };

typedef struct {
    int used;
    char key[16];
    uint8_t data[64];
    size_t len;
} fake_nvs_entry_t;

typedef struct {
    int64_t clock_us;   // esp_timer / vTaskDelay clock
    int64_t now_s;      // time() clock used by the frame cache
    unsigned busy_polls;
    unsigned polls_left;
    int in_wait;
    int max_transfer;
    unsigned violations;
    unsigned bus_frees;
    unsigned nvs_writes;
    fake_nvs_entry_t nvs[FAKE_NVS_ENTRIES];
    const uint8_t *expected_frame;
} fake_idf_t;

extern fake_idf_t fake;

// Clears the trace and counters; keeps NVS contents, clock and configuration.
void fake_idf_reset(void);
// A reset other than a deep-sleep wake: RTC_DATA_ATTR variables return to 0.
// NVS is kept; the test sets now_s to whatever the restarted clock reads.
void fake_idf_power_cycle(void);
const char *fake_idf_trace(void);
int fake_nvs_has(const char *key);
