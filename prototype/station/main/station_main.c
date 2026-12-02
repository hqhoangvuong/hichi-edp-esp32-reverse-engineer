// Station app, plan 2: one update per wake, then deep sleep until the next.
//
// Wake -> Wi-Fi -> internet time (once a day) -> Open-Meteo -> radio off ->
// draw (calendar, or "Clock not set" without a valid clock) -> panel update ->
// deep sleep. The forecast and the last sync time survive deep sleep in RTC
// memory. Settings: idf.py menuconfig -> "Station settings".

#include <stdint.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>

#include "esp_attr.h"
#include "esp_log.h"
#include "esp_sleep.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "hichi_display.h"
#include "station_aht20.h"
#include "station_bus.h"
#include "station_ds3231.h"
#include "station_forecast.h"
#include "station_schedule.h"
#include "station_screen.h"
#include "time_sync.h"
#include "weather_fetch.h"
#include "wifi_link.h"

static const char *const TAG = "station";

enum {
    WIFI_TIMEOUT_MS = 10000,
    HTTP_TIMEOUT_MS = 10000,
    SNTP_ATTEMPT_MS = 8000,
    BODY_SIZE = 4096,
    CLOCK_RETRY_S = 2 * 60,  // keep in step with station_clock_not_set_texts()
    MIN_SLEEP_S = 60,
};

static RTC_DATA_ATTR station_weather_cache_t s_cache;
static RTC_DATA_ATTR int64_t s_last_sync_utc;

static uint8_t s_frame[HICHI_DISPLAY_FRAME_BYTES];
static char s_body[BODY_SIZE];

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

static void fetch_weather(int64_t now)
{
    char url[512];
    if (!station_forecast_url(CONFIG_STATION_LATITUDE, CONFIG_STATION_LONGITUDE, url, sizeof(url))) {
        ESP_LOGE(TAG, "weather: latitude/longitude setting is not a plain decimal number");
        return;
    }
    size_t length = 0;
    const esp_err_t err = weather_fetch(url, s_body, sizeof(s_body), &length, HTTP_TIMEOUT_MS);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "weather: fetch failed (%s)", esp_err_to_name(err));
        return;
    }
    ESP_LOGI(TAG, "weather: fetched %u bytes (main stack: %u bytes never used)", (unsigned)length,
             (unsigned)uxTaskGetStackHighWaterMark(NULL));
    station_forecast_t forecast;
    if (!station_forecast_parse(s_body, length, &forecast)) {
        ESP_LOGW(TAG, "weather: reply rejected");
        return;
    }
    s_cache = (station_weather_cache_t){.valid = true, .fetched_utc = now, .forecast = forecast};
}

static void open_bus(station_i2c_t *bus)
{
    const esp_err_t err = station_bus_open(bus);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "i2c: failed (%s)", esp_err_to_name(err));
        return;
    }
    const bool aht20 = station_bus_probe(STATION_AHT20_ADDRESS);
    const bool ds3231 = station_bus_probe(STATION_DS3231_ADDRESS);
    ESP_LOGI(TAG, "i2c: aht20=%s ds3231=%s", aht20 ? "found" : "missing",
             ds3231 ? "found" : "missing");
}

// Hardware test: do the two modules disturb each other on the shared bus?
static void soak_bus(const station_i2c_t *bus)
{
    const int reads = CONFIG_STATION_BUS_SOAK_READS;
    int aht20_errors = 0, ds3231_errors = 0;
    for (int i = 0; i < reads; ++i) {
        station_indoor_t indoor;
        int64_t utc = 0;
        aht20_errors += station_aht20_read(bus, 0, &indoor) != STATION_AHT20_OK;
        // A stopped clock answered correctly; only no answer or garbage counts.
        const station_rtc_status_t rtc = station_ds3231_read(bus, &utc);
        ds3231_errors += rtc == STATION_RTC_ABSENT || rtc == STATION_RTC_INVALID;
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
    if (reads > 0) {
        ESP_LOGI(TAG, "soak: %d reads, aht20 errors %d, ds3231 errors %d", reads, aht20_errors,
                 ds3231_errors);
    }
}

// Wi-Fi, time and weather. The radio is off when this returns.
static void go_online(void)
{
    if (CONFIG_STATION_WIFI_SSID[0] == '\0') {
        ESP_LOGW(TAG, "wifi: not configured (idf.py menuconfig -> Station settings)");
        return;
    }
    int elapsed_ms = 0;
    esp_err_t err = wifi_link_up(CONFIG_STATION_WIFI_SSID, CONFIG_STATION_WIFI_PASSWORD,
                                 WIFI_TIMEOUT_MS, &elapsed_ms);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "wifi: failed (%s)", esp_err_to_name(err));
        wifi_link_down();
        return;
    }
    ESP_LOGI(TAG, "wifi: connected in %d ms", elapsed_ms);
    if (station_time_sync_due(time(NULL), s_last_sync_utc)) {
        // How far the clock had drifted since the last sync (timer drift is
        // only visible here, since time() and the sleep timer share a clock).
        struct timeval before, after;
        gettimeofday(&before, NULL);
        const bool was_valid = station_clock_valid(before.tv_sec);
        const int64_t start_us = esp_timer_get_time();
        err = time_sync(SNTP_ATTEMPT_MS);
        if (err == ESP_OK) {
            gettimeofday(&after, NULL);
            s_last_sync_utc = time(NULL);
            if (was_valid) {
                const int64_t expected_us = (int64_t)before.tv_sec * 1000000 + before.tv_usec +
                                            (esp_timer_get_time() - start_us);
                const int64_t actual_us = (int64_t)after.tv_sec * 1000000 + after.tv_usec;
                ESP_LOGI(TAG, "time: synced (clock was off by %lld ms)",
                         (long long)((actual_us - expected_us) / 1000));
            } else {
                ESP_LOGI(TAG, "time: synced (clock was not set)");
            }
        } else {
            ESP_LOGW(TAG, "time: sync failed (%s)", esp_err_to_name(err));
        }
    }
    const int64_t now = time(NULL);
    if (station_clock_valid(now)) {
        fetch_weather(now);
    }
    wifi_link_down();
}

static void update_display(void)
{
    hichi_display_outcome_t outcome = HICHI_DISPLAY_UNCHANGED;
    const int64_t start = esp_timer_get_time();
    const esp_err_t err = hichi_display_update(s_frame, sizeof(s_frame), NULL, &outcome);
    const long long ms = (esp_timer_get_time() - start) / 1000;
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "display: %s in %lld ms", outcome_text(outcome), ms);
    } else {
        ESP_LOGE(TAG, "display: failed (%s)", esp_err_to_name(err));
    }
}

static void sleep_for(int64_t seconds)
{
    if (seconds < MIN_SLEEP_S) {
        seconds = MIN_SLEEP_S;
    }
    esp_sleep_enable_timer_wakeup((uint64_t)seconds * 1000000ULL);
    esp_deep_sleep_start();
}

void app_main(void)
{
    // Give native USB time to reconnect so the log can be read.
    vTaskDelay(pdMS_TO_TICKS(3000));
    station_i2c_t bus;
    open_bus(&bus);
    soak_bus(&bus);
    station_bus_close();
    const bool timer = (esp_sleep_get_wakeup_causes() & (1u << ESP_SLEEP_WAKEUP_TIMER)) != 0;
    int64_t now = time(NULL);
    if (station_clock_valid(now)) {
        const station_local_t t = station_local_from_utc(now);
        ESP_LOGI(TAG, "wake: cause=%s local=%04d-%02u-%02u %02u:%02u:%02u", timer ? "timer" : "reset",
                 t.date.year, t.date.month, t.date.day, t.hour, t.minute, t.second);
    } else {
        ESP_LOGI(TAG, "wake: cause=%s, clock not set", timer ? "timer" : "reset");
    }

    go_online();
    now = time(NULL);
    const station_power_t power = {.external = true};  // USB prototype (spec 7)

    if (!station_clock_valid(now)) {
        station_clock_not_set_draw(&power, s_frame);
        update_display();
        ESP_LOGI(TAG, "sleep: clock not set, next try in %d s", CLOCK_RETRY_S);
        sleep_for(CLOCK_RETRY_S);
    }

    const station_hours_t hours = {(uint8_t)CONFIG_STATION_ACTIVE_START_HOUR,
                                   (uint8_t)CONFIG_STATION_ACTIVE_END_HOUR};
    const station_next_t next = station_next_wake(now, hours);
    const station_local_t local = station_local_from_utc(now);
    station_screen_t screen;
    memset(&screen, 0, sizeof(screen));
    screen.today = local.date;
    screen.hour = local.hour;
    screen.minute = local.minute;
    station_weather_build(&s_cache, now, next.last_of_day, CONFIG_STATION_PLACE, &screen.weather);
    screen.indoor.available = false;  // AHT20: plan 3
    screen.power = power;
    screen.holiday_mask = STATION_HOLIDAYS_ALL;
    screen.birthdays = NULL;  // setup page: plan 4
    screen.birthday_count = 0;
    station_screen_draw(&screen, s_frame);
    update_display();

    const station_local_t wake = station_local_from_utc(next.wake_utc);
    const int64_t seconds = next.wake_utc - (int64_t)time(NULL);
    ESP_LOGI(TAG, "sleep: next wake %02u:%02u (%lld s)%s", wake.hour, wake.minute, (long long)seconds,
             next.last_of_day ? ", evening screen" : "");
    sleep_for(seconds);
}
