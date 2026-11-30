// Frame-rate experiment (reverse-engineering/PANEL-RESEARCH.md, "Faster
// refresh"). Shows the same test image at 65 Hz, 75 Hz and then the stock
// 50 Hz. Each step is a full stock update in which only the PLL byte (0x30)
// differs. The serial log gives each refresh's BUSY time; photographs of the
// screen show the colour cost. The last step leaves a clean stock-rate image.
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "hichi_display.h"
#include "test_screen.h"

static const char *const TAG = "frame_rate_test";
static uint8_t frame[HICHI_DISPLAY_FRAME_BYTES];

static const struct {
    uint8_t pll;
    const char *hz;
} steps[] = {
    {0x03, "65"},
    {0x04, "75"},
    {0x02, "50"},  // stock rate, restores a clean image
};

enum {
    STEP_COUNT = sizeof(steps) / sizeof(steps[0]),
    PAUSE_MS = 90000,  // time to photograph the screen
};

void app_main(void)
{
    // Wait for native USB to reconnect before the first log line.
    vTaskDelay(pdMS_TO_TICKS(3000));
    ESP_LOGI(TAG, "Frame-rate experiment: %d steps, %d s pause after each step but the last",
             STEP_COUNT, PAUSE_MS / 1000);
    for (int i = 0; i < STEP_COUNT; ++i) {
        test_screen_draw(frame, steps[i].hz, i + 1, STEP_COUNT, steps[i].pll);
        ESP_LOGI(TAG, "Step %d/%d: %s Hz (PLL 0x%02x)", i + 1, STEP_COUNT, steps[i].hz,
                 steps[i].pll);
        const esp_err_t result = hichi_display_frame_rate_test(frame, sizeof(frame), steps[i].pll);
        if (result != ESP_OK) {
            // The driver sends nothing more to a panel that failed mid-update.
            ESP_LOGE(TAG, "Step %d stopped: %s. No further steps.", i + 1, esp_err_to_name(result));
            return;
        }
        if (i + 1 < STEP_COUNT) {
            ESP_LOGI(TAG, "Step %d done. Photograph the screen; next step in %d s.", i + 1,
                     PAUSE_MS / 1000);
            vTaskDelay(pdMS_TO_TICKS(PAUSE_MS));
        }
    }
    ESP_LOGI(TAG, "Experiment done. The screen shows the stock-rate image.");
}
