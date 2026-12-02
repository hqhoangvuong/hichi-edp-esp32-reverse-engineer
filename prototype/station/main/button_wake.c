#include "button_wake.h"

#include <stdbool.h>

#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_sleep.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *const TAG = "station";

enum {
    PIN = GPIO_NUM_2,
    POLL_MS = 10,
    RELEASE_WAIT_MS = 10000,
};

static void configure_pin(void)
{
    const gpio_config_t config = {
        .pin_bit_mask = 1ULL << PIN,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    gpio_config(&config);
}

static bool pressed(void)
{
    return gpio_get_level(PIN) == 0;
}

station_button_t button_wake_check(void)
{
    const bool woken = (esp_sleep_get_wakeup_causes() & (1u << ESP_SLEEP_WAKEUP_GPIO)) != 0;
    configure_pin();
    const int64_t start_us = esp_timer_get_time();
    int64_t held_ms = 0;
    while (woken && pressed() && held_ms < STATION_LONG_PRESS_MS) {
        vTaskDelay(pdMS_TO_TICKS(POLL_MS));
        held_ms = (esp_timer_get_time() - start_us) / 1000;
    }
    return station_button_decide(woken, (uint32_t)held_ms);
}

void button_wake_arm(void)
{
    configure_pin();
    for (int waited_ms = 0; pressed() && waited_ms < RELEASE_WAIT_MS; waited_ms += POLL_MS) {
        vTaskDelay(pdMS_TO_TICKS(POLL_MS));
    }
    if (pressed()) {
        ESP_LOGW(TAG, "button: still held, only the timer can wake the station");
        return;
    }
    const esp_err_t err =
        esp_sleep_enable_gpio_wakeup_on_hp_periph_powerdown(1ULL << PIN, ESP_GPIO_WAKEUP_GPIO_LOW);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "button: cannot wake the station (%s)", esp_err_to_name(err));
    }
}
