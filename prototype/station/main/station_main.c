// Station app, plan 1: shows the sample screen (fixed date, no Wi-Fi), then
// logs which pin the button pulls low, in 30-second windows, forever.

#include "button_probe.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "hichi_display.h"
#include "station_sample.h"

static const char *const TAG = "station";
static uint8_t frame[HICHI_DISPLAY_FRAME_BYTES];

static const char *outcome_text(hichi_display_outcome_t outcome)
{
    switch (outcome) {
    case HICHI_DISPLAY_REFRESHED:
        return "refreshed";
    case HICHI_DISPLAY_UNCHANGED:
        return "unchanged, refresh skipped";
    case HICHI_DISPLAY_DEFERRED_TEMPERATURE:
        return "deferred (temperature)";
    default:
        return "unknown";
    }
}

void app_main(void)
{
    // Wait for native USB to reconnect before logging.
    vTaskDelay(pdMS_TO_TICKS(3000));
    station_screen_t screen;
    station_sample_model(&screen);
    // Same model and drawing as prototype/host_test/build/station_sample.bin.
    station_screen_draw(&screen, frame);
    hichi_display_outcome_t outcome = HICHI_DISPLAY_UNCHANGED;
    const int64_t start = esp_timer_get_time();
    const esp_err_t result = hichi_display_update(frame, sizeof(frame), NULL, &outcome);
    const int64_t elapsed_ms = (esp_timer_get_time() - start) / 1000;
    if (result == ESP_OK) {
        ESP_LOGI(TAG, "Sample screen %s in %lld ms", outcome_text(outcome), (long long)elapsed_ms);
    } else {
        ESP_LOGE(TAG, "Display update failed: %s", esp_err_to_name(result));
    }
    for (;;) {
        ESP_LOGI(TAG, "Press the button a few times now (30 s window)");
        button_probe_window(30);
    }
}
