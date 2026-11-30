#include "demo_screen.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "hichi_display.h"

static const char *const TAG = "gfx_demo";
static uint8_t frame[HICHI_DISPLAY_FRAME_BYTES];

void app_main(void)
{
    // Wait for native USB to reconnect before reporting the result.
    vTaskDelay(pdMS_TO_TICKS(3000));
    // Same function the host renders to prototype/host_test/build/demo_screen.bin,
    // so tools/epd-preview.html shows exactly this frame.
    demo_screen_draw(frame);
    bool refreshed;
    const esp_err_t result = hichi_display_show(frame, sizeof(frame), &refreshed);
    if (result == ESP_OK) {
        ESP_LOGI(TAG, "%s", refreshed ? "Demo screen refreshed and digest saved"
                                    : "Frame unchanged. Skipped panel refresh.");
    } else {
        ESP_LOGE(TAG, "Demo stopped: %s", esp_err_to_name(result));
    }
}
