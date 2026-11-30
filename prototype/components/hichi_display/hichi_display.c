#include "hichi_display.h"

#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "epd_bus_esp32.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "frame_update.h"
#include "hichi_epd.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "sha/sha_core.h"

_Static_assert((int)HICHI_DISPLAY_FRAME_BYTES == (int)HICHI_EPD_FRAME_BYTES, "frame size");

static const char *const TAG = "hichi_display";
static const char *const CACHE_NAMESPACE = "hichi_epd";
// v3 record: SHA-256 (32 bytes) + shown time (int64 seconds) + clock run
// (uint32), integers little endian.
static const char *const FRAME_KEY = "frame_v3";
// Earlier prototypes: v1 (digest only) and v2 (digest + time, no clock run).
// Neither can prove its age; both are erased on invalidation.
static const char *const LEGACY_FRAME_KEYS[] = {"frame_sha256_v1", "frame_v2"};

enum { RECORD_BYTES = HICHI_FRAME_DIGEST_BYTES + 8 + 4 };

// The current unbroken run of time(). RTC memory keeps it across deep sleep;
// every other reset reloads it as 0 (bootloader esp_image_format.c), which is
// exactly when time() may have restarted.
static RTC_DATA_ATTR uint32_t s_clock_run;

typedef struct {
    bool benchmark;  // region benchmark after the full refresh
    bool force;      // refresh even if unchanged; leave the record invalid
    uint8_t pll;     // 0x30 value for this update
} run_mode_t;

typedef struct {
    nvs_handle_t nvs;
    run_mode_t mode;
} cache_ctx_t;

static esp_err_t log_error(const char *what, esp_err_t error)
{
    if (error != ESP_OK) {
        ESP_LOGE(TAG, "%s: %s", what, esp_err_to_name(error));
    }
    return error;
}

static int cache_digest(void *ctx, const uint8_t *frame, uint8_t out[HICHI_FRAME_DIGEST_BYTES])
{
    (void)ctx;
    esp_sha(SHA2_256, frame, HICHI_DISPLAY_FRAME_BYTES, out);
    return ESP_OK;
}

static int cache_load(void *ctx, hichi_frame_record_t *out, hichi_cache_state_t *state)
{
    const cache_ctx_t *cache = ctx;
    uint8_t blob[RECORD_BYTES];
    size_t size = sizeof(blob);
    const esp_err_t result = nvs_get_blob(cache->nvs, FRAME_KEY, blob, &size);
    if (result == ESP_OK && size == RECORD_BYTES) {
        memcpy(out->digest, blob, HICHI_FRAME_DIGEST_BYTES);
        uint64_t time = 0;
        for (int i = 7; i >= 0; --i) {
            time = (time << 8) | blob[HICHI_FRAME_DIGEST_BYTES + i];
        }
        out->time_s = (int64_t)time;
        uint32_t run = 0;
        for (int i = 3; i >= 0; --i) {
            run = (run << 8) | blob[HICHI_FRAME_DIGEST_BYTES + 8 + i];
        }
        out->clock_run = run;
        *state = HICHI_CACHE_PRESENT;
    } else if (result == ESP_ERR_NVS_NOT_FOUND) {
        // A legacy record cannot prove its age; erase it before refreshing.
        *state = HICHI_CACHE_MISSING;
        for (size_t i = 0; i < sizeof(LEGACY_FRAME_KEYS) / sizeof(LEGACY_FRAME_KEYS[0]); ++i) {
            size_t legacy = 0;
            if (nvs_get_blob(cache->nvs, LEGACY_FRAME_KEYS[i], NULL, &legacy) == ESP_OK) {
                *state = HICHI_CACHE_INVALID;
            }
        }
    } else {
        // Wrong size or unreadable: treat as stale and erase before refreshing.
        *state = HICHI_CACHE_INVALID;
    }
    return ESP_OK;
}

static esp_err_t erase_key(nvs_handle_t nvs, const char *key)
{
    const esp_err_t result = nvs_erase_key(nvs, key);
    return result == ESP_ERR_NVS_NOT_FOUND ? ESP_OK : result;
}

static int cache_invalidate(void *ctx)
{
    const cache_ctx_t *cache = ctx;
    esp_err_t result = erase_key(cache->nvs, FRAME_KEY);
    for (size_t i = 0; result == ESP_OK && i < sizeof(LEGACY_FRAME_KEYS) / sizeof(LEGACY_FRAME_KEYS[0]); ++i) {
        result = erase_key(cache->nvs, LEGACY_FRAME_KEYS[i]);
    }
    if (result == ESP_OK) {
        result = nvs_commit(cache->nvs);
    }
    return log_error("invalidate frame cache", result);
}

static int cache_store(void *ctx, const hichi_frame_record_t *record)
{
    const cache_ctx_t *cache = ctx;
    uint8_t blob[RECORD_BYTES];
    memcpy(blob, record->digest, HICHI_FRAME_DIGEST_BYTES);
    const uint64_t time = (uint64_t)record->time_s;
    for (int i = 0; i < 8; ++i) {
        blob[HICHI_FRAME_DIGEST_BYTES + i] = (uint8_t)(time >> (8 * i));
    }
    for (int i = 0; i < 4; ++i) {
        blob[HICHI_FRAME_DIGEST_BYTES + 8 + i] = (uint8_t)(record->clock_run >> (8 * i));
    }
    esp_err_t result = nvs_set_blob(cache->nvs, FRAME_KEY, blob, sizeof(blob));
    if (result == ESP_OK) {
        result = nvs_commit(cache->nvs);
    }
    return log_error("store frame cache", result);
}

static esp_err_t run_region_benchmark(hichi_epd_t *panel);

static const run_mode_t DEFAULT_RUN = {.pll = HICHI_EPD_PLL_DEFAULT};

static int panel_refresh(void *ctx, const uint8_t *frame)
{
    const cache_ctx_t *cache = ctx;
    hichi_epd_esp32_t dev;
    esp_err_t result = log_error("open display bus", hichi_epd_esp32_open(&dev));
    if (result != ESP_OK) {
        return result;
    }
    hichi_epd_t panel;
    hichi_epd_init(&panel, &dev.bus);
    panel.pll = cache->mode.pll;
    int epd = HICHI_EPD_OK;
    if (cache->mode.benchmark) {
        epd = hichi_epd_begin(&panel);
        if (epd == HICHI_EPD_OK) {
            epd = hichi_epd_write_window(&panel, frame, HICHI_EPD_ROW_BYTES, 0, 0,
                                         HICHI_EPD_WIDTH, HICHI_EPD_HEIGHT);
        }
        if (epd == HICHI_EPD_OK) {
            epd = hichi_epd_refresh_full(&panel);
        }
        if (epd == HICHI_EPD_OK) {
            result = run_region_benchmark(&panel);
        }
        if (epd == HICHI_EPD_OK && result == ESP_OK) {
            epd = hichi_epd_hibernate(&panel);
        }
        if (epd == HICHI_EPD_OK && result == ESP_OK) {
            hichi_epd_board_off(&panel);
        }
    } else {
        epd = hichi_epd_update_cycle(&panel, frame);
    }
    if (epd != HICHI_EPD_OK) {
        // Stop here. No further commands are sent to a panel in an unknown state.
        ESP_LOGE(TAG, "Panel update stopped: %s", hichi_epd_err_name(epd));
        result = hichi_epd_esp32_error(&dev, epd);
    } else if (result == ESP_OK) {
        ESP_LOGI(TAG, "Panel hibernated");
    }
    const esp_err_t close_result = log_error("close display bus", hichi_epd_esp32_close(&dev));
    return result != ESP_OK ? result : close_result;
}

static esp_err_t run_region_benchmark(hichi_epd_t *panel)
{
    enum { SIDE = 40, LEFT = 240, TOP = 32, PAUSE_MS = 30000 };
    static const struct {
        uint8_t fill;
        const char *label;
    } steps[] = {
        {0x00, "region white to black"},
        {0x55, "region black to white"},
        {0x00, "region white to black repeat"},
        {0x55, "region black to white repeat"},
        {0xff, "region white to red"},
        {0xaa, "region red to yellow"},
    };
    uint8_t pixels[(SIDE / 4) * SIDE];
    for (size_t i = 0; i < sizeof(steps) / sizeof(steps[0]); ++i) {
        ESP_LOGI(TAG, "Inspect the display. Next update in 30 seconds: %s", steps[i].label);
        panel->bus->delay_ms(panel->bus->ctx, PAUSE_MS);
        memset(pixels, steps[i].fill, sizeof(pixels));
        int epd = hichi_epd_write_window(panel, pixels, SIDE / 4, LEFT, TOP, SIDE, SIDE);
        if (epd == HICHI_EPD_OK) {
            epd = hichi_epd_refresh_window(panel, LEFT, TOP, SIDE, SIDE);
        }
        if (epd != HICHI_EPD_OK) {
            ESP_LOGE(TAG, "%s: %s", steps[i].label, hichi_epd_err_name(epd));
            return epd == HICHI_EPD_ERR_TIMEOUT ? ESP_ERR_TIMEOUT : ESP_FAIL;
        }
    }
    return ESP_OK;
}

static esp_err_t apply_frame(const uint8_t *frame, size_t size, run_mode_t mode,
                             const hichi_display_options_t *options,
                             hichi_display_outcome_t *outcome)
{
    if (frame == NULL || size != HICHI_DISPLAY_FRAME_BYTES || outcome == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    *outcome = HICHI_DISPLAY_UNCHANGED;
    const hichi_display_options_t defaults = {0};
    if (options == NULL) {
        options = &defaults;
    }
    // Never erase NVS here: it holds the device's provisioning data.
    esp_err_t result = log_error("nvs_flash_init", nvs_flash_init());
    if (result != ESP_OK) {
        return result;
    }
    cache_ctx_t cache = {.mode = mode};
    result = log_error("nvs_open", nvs_open(CACHE_NAMESPACE, NVS_READWRITE, &cache.nvs));
    if (result != ESP_OK) {
        return result;
    }
    const hichi_frame_update_ops_t ops = {
        .ctx = &cache,
        .digest = cache_digest,
        .load = cache_load,
        .invalidate = cache_invalidate,
        .store = cache_store,
        .refresh = panel_refresh,
    };
    const hichi_frame_policy_t policy = {
        .force = mode.force,
        // System time keeps counting across deep sleep (RTC). It may restart
        // on any other reset, which starts a new clock run.
        .now_s = (int64_t)time(NULL),
        .clock_run = &s_clock_run,
        .max_age_s = options->max_age_s != 0 ? options->max_age_s : HICHI_DISPLAY_DEFAULT_MAX_AGE_S,
        .temperature_known = options->temperature_known,
        .temperature_c = options->temperature_c,
    };
    hichi_frame_outcome_t frame_outcome;
    result = hichi_frame_update(&ops, frame, &policy, &frame_outcome);
    nvs_close(cache.nvs);
    if (result == ESP_OK) {
        *outcome = frame_outcome == HICHI_FRAME_REFRESHED ? HICHI_DISPLAY_REFRESHED
                 : frame_outcome == HICHI_FRAME_DEFERRED_TEMPERATURE
                     ? HICHI_DISPLAY_DEFERRED_TEMPERATURE
                     : HICHI_DISPLAY_UNCHANGED;
        if (*outcome == HICHI_DISPLAY_DEFERRED_TEMPERATURE) {
            const int tenths = (int)(options->temperature_c * 10.0f);
            ESP_LOGW(TAG, "Refresh deferred: %d.%d C is outside the panel's %d..%d C range",
                     tenths / 10, abs(tenths % 10), HICHI_PANEL_MIN_C, HICHI_PANEL_MAX_C);
        }
    }
    return result;
}

esp_err_t hichi_display_update(const uint8_t *frame, size_t size,
                               const hichi_display_options_t *options,
                               hichi_display_outcome_t *outcome)
{
    return apply_frame(frame, size, DEFAULT_RUN, options, outcome);
}

esp_err_t hichi_display_show(const uint8_t *frame, size_t size, bool *refreshed)
{
    if (refreshed == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    hichi_display_outcome_t outcome;
    const esp_err_t result = apply_frame(frame, size, DEFAULT_RUN, NULL, &outcome);
    *refreshed = result == ESP_OK && outcome == HICHI_DISPLAY_REFRESHED;
    return result;
}

esp_err_t hichi_display_frame_rate_test(const uint8_t *frame, size_t size, uint8_t pll)
{
    if (pll > HICHI_EPD_PLL_MAX) {
        return ESP_ERR_INVALID_ARG;
    }
    ESP_LOGW(TAG, "Frame-rate experiment: PLL 0x%02x instead of default 0x%02x", pll,
             HICHI_EPD_PLL_DEFAULT);
    const run_mode_t mode = {.force = true, .pll = pll};
    hichi_display_outcome_t outcome;
    return apply_frame(frame, size, mode, NULL, &outcome);
}

esp_err_t hichi_display_benchmark(const uint8_t *frame, size_t size)
{
    const run_mode_t mode = {.benchmark = true, .force = true, .pll = HICHI_EPD_PLL_DEFAULT};
    hichi_display_outcome_t outcome;
    return apply_frame(frame, size, mode, NULL, &outcome);
}
