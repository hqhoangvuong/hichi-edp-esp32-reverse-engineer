#include <string.h>
#include <time.h>

#include "esp_attr.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "hichi_display.h"

static const char *const TAG = "display_test";
static DMA_ATTR uint8_t frame[HICHI_DISPLAY_FRAME_BYTES];

static void draw_test_pattern(void)
{
    for (unsigned y = 0; y < HICHI_DISPLAY_HEIGHT; ++y) {
        uint8_t *row = frame + y * HICHI_DISPLAY_ROW_BYTES;
        memset(row, y < HICHI_DISPLAY_HEIGHT / 2 ? 0x00 : 0xaa, HICHI_DISPLAY_ROW_BYTES / 2);
        memset(row + HICHI_DISPLAY_ROW_BYTES / 2, y < HICHI_DISPLAY_HEIGHT / 2 ? 0x55 : 0xff, HICHI_DISPLAY_ROW_BYTES / 2);
        if (y >= 24 && y < 76) {
            // The white L matches the stock upload test pattern.
            memset(row + 24 / 4, 0x55, (y < 60 ? 40 - 24 : 80 - 24) / 4);
        }
        if (y >= 32 && y < 72) {
            // Mark this frame so a refresh against the original digest is visible.
            memset(row + 320 / 4, 0x00, 40 / 4);
        }
    }
}

void app_main(void)
{
    // Wait for native USB to reconnect before reporting the test result.
    vTaskDelay(pdMS_TO_TICKS(3000));
    draw_test_pattern();
#if HICHI_REGION_BENCHMARK
    const esp_err_t result = hichi_display_benchmark(frame, sizeof(frame));
    if (result == ESP_OK) {
        ESP_LOGI(TAG, "Region benchmark complete");
    }
#else
    // The second call in the same boot checks the skip path: a reset usually
    // restarts time(), which the 24 h age rule treats as expired.
    esp_err_t result = ESP_OK;
    for (int call = 1; call <= 2 && result == ESP_OK; ++call) {
        bool refreshed;
        result = hichi_display_show(frame, sizeof(frame), &refreshed);
        if (result == ESP_OK) {
            ESP_LOGI(TAG, "Call %d at time() %lld s: %s", call, (long long)time(NULL),
                     refreshed ? "Frame refreshed and digest saved"
                               : "Frame unchanged. Skipped panel refresh.");
        }
    }
#endif
    if (result != ESP_OK) {
        ESP_LOGE(TAG, "Display test stopped: %s", esp_err_to_name(result));
    }
}
