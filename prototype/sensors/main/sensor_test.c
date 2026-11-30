#include <inttypes.h>
#include <math.h>
#include <stdint.h>

#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_sleep.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

enum {
    SAMPLE_COUNT = 32,
    SAMPLE_INTERVAL_MS = 5,
    ADC_MAX_RAW = 4095,
    ADC_MAX_MV = 2500,
    SLEEP_SECONDS = 60,
};

static const char *const TAG = "sensor_test";
static const double NTC_SUPPLY_MV = 3300.0;
static const double NTC_PULL_DOWN_OHMS = 100000.0;
static const double NTC_R25_OHMS = 100000.0;
static const double NTC_BETA_K = 3950.0;

typedef struct {
    int raw;
    int millivolts;
    bool calibrated;
    bool clipped;
} adc_sample_t;

static esp_err_t read_channel(adc_oneshot_unit_handle_t adc, adc_channel_t channel,
                              adc_sample_t *sample)
{
    const adc_oneshot_chan_cfg_t config = {
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_12,
    };
    esp_err_t result = adc_oneshot_config_channel(adc, channel, &config);
    if (result != ESP_OK) {
        return result;
    }

    int raw_sum = 0;
    for (unsigned i = 0; i < SAMPLE_COUNT; ++i) {
        int raw;
        result = adc_oneshot_read(adc, channel, &raw);
        if (result != ESP_OK) {
            return result;
        }
        sample->clipped |= (raw <= 0 || raw >= ADC_MAX_RAW);
        raw_sum += raw;
        vTaskDelay(pdMS_TO_TICKS(SAMPLE_INTERVAL_MS) + 1);
    }
    sample->raw = (raw_sum + SAMPLE_COUNT / 2) / SAMPLE_COUNT;

    const adc_cali_curve_fitting_config_t calibration = {
        .unit_id = ADC_UNIT_1,
        .chan = channel,
        .atten = config.atten,
        .bitwidth = config.bitwidth,
    };
    adc_cali_handle_t handle;
    result = adc_cali_create_scheme_curve_fitting(&calibration, &handle);
    if (result == ESP_OK) {
        result = adc_cali_raw_to_voltage(handle, sample->raw, &sample->millivolts);
        sample->calibrated = result == ESP_OK;
        adc_cali_delete_scheme_curve_fitting(handle);
    }
    if (result != ESP_OK) {
        ESP_LOGW(TAG, "ADC1 channel %d calibration unavailable: %s", channel, esp_err_to_name(result));
    }
    return ESP_OK;
}

static double thermistor_celsius(int millivolts)
{
    const double resistance = NTC_PULL_DOWN_OHMS * (NTC_SUPPLY_MV / millivolts - 1.0);
    return 1.0 / (1.0 / 298.15 + log(resistance / NTC_R25_OHMS) / NTC_BETA_K) - 273.15;
}

static void log_measurement(const char *name, const adc_sample_t *sample, esp_err_t result, bool battery)
{
    if (result != ESP_OK) {
        ESP_LOGE(TAG, "%s read failed: %s", name, esp_err_to_name(result));
        return;
    }
    ESP_LOGI(TAG, "%s ADC average=%d of %d", name, sample->raw, ADC_MAX_RAW);
    if (!sample->calibrated) {
        return;
    }
    ESP_LOGI(TAG, "%s ADC input=%d mV", name, sample->millivolts);
    if (sample->clipped || sample->millivolts <= 0 || sample->millivolts > ADC_MAX_MV) {
        ESP_LOGW(TAG, "%s conversion skipped: ADC clipped or voltage outside range", name);
        return;
    }
    if (battery) {
        ESP_LOGI(TAG, "Battery estimate=%d mV (nominal 2:1 divider)", 2 * sample->millivolts);
    } else {
        ESP_LOGI(TAG, "Temperature estimate=%.1f C (provisional NTC parameters)",
                 thermistor_celsius(sample->millivolts));
    }
}

void app_main(void)
{
    // Leave enough time for native USB serial to reconnect on timer wake.
    vTaskDelay(pdMS_TO_TICKS(3000));
    const esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();
    ESP_LOGI(TAG, "Wake cause=%s (%d); uptime=%" PRId64 " ms",
             cause == ESP_SLEEP_WAKEUP_TIMER ? "timer" : "other", cause,
             esp_timer_get_time() / 1000);

    const adc_oneshot_unit_init_cfg_t init = {
        .unit_id = ADC_UNIT_1,
    };
    adc_oneshot_unit_handle_t adc;
    const esp_err_t init_result = adc_oneshot_new_unit(&init, &adc);
    if (init_result == ESP_OK) {
        adc_sample_t battery = {0};
        adc_sample_t temperature = {0};
        esp_err_t result = read_channel(adc, ADC_CHANNEL_1, &battery);
        log_measurement("Battery (GPIO1)", &battery, result, true);
        result = read_channel(adc, ADC_CHANNEL_0, &temperature);
        log_measurement("Thermistor (GPIO0)", &temperature, result, false);
        adc_oneshot_del_unit(adc);
    } else {
        ESP_LOGE(TAG, "ADC setup failed: %s", esp_err_to_name(init_result));
    }

    const esp_err_t sleep_result = esp_sleep_enable_timer_wakeup(SLEEP_SECONDS * 1000000ULL);
    if (sleep_result != ESP_OK) {
        ESP_LOGE(TAG, "Timer wake configuration failed: %s", esp_err_to_name(sleep_result));
        return;
    }
    ESP_LOGI(TAG, "Entering deep sleep for %d seconds", SLEEP_SECONDS);
    vTaskDelay(pdMS_TO_TICKS(200));
    esp_deep_sleep_start();
}
