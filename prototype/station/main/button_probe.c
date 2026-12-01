#include "button_probe.h"

#include <stdbool.h>

#include "driver/gpio.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *const TAG = "button_probe";

void button_probe_window(int seconds)
{
    static bool configured;
    if (!configured) {
        const gpio_config_t config = {
            .pin_bit_mask = (1ULL << GPIO_NUM_2) | (1ULL << GPIO_NUM_21),
            .mode = GPIO_MODE_INPUT,
            .pull_up_en = GPIO_PULLUP_ENABLE,
            .pull_down_en = GPIO_PULLDOWN_DISABLE,
            .intr_type = GPIO_INTR_DISABLE,
        };
        ESP_ERROR_CHECK(gpio_config(&config));
        configured = true;
    }
    const int samples = seconds * 20;
    int low2 = 0, low21 = 0;
    for (int i = 0; i < samples; ++i) {
        low2 += gpio_get_level(GPIO_NUM_2) == 0;
        low21 += gpio_get_level(GPIO_NUM_21) == 0;
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    ESP_LOGI(TAG, "button probe: GPIO2 low in %d of %d samples, GPIO21 low in %d of %d samples",
             low2, samples, low21, samples);
}
