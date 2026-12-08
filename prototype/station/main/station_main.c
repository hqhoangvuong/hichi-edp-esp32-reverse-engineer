// Station app: one update per wake, then deep sleep until the next.
//
// Wake -> SHT3x and DS3231 -> Wi-Fi -> internet time (once a day, also written
// to the DS3231) -> Open-Meteo -> radio off ->
// draw (calendar, or "Clock not set" without a valid clock) -> panel update ->
// deep sleep. The forecast and the last sync time survive deep sleep in RTC
// memory. The settings come from NVS and are set from a phone (setup_portal.c).

#include <stdint.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>

#include "bootloader_random.h"
#include "button_wake.h"
#include "esp_attr.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_sleep.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "hichi_display.h"
#include "station_bus.h"
#include "station_clock.h"
#include "station_ds3231.h"
#include "station_forecast.h"
#include "station_metar.h"
#include "station_schedule.h"
#include "settings_store.h"
#include "setup_portal.h"
#include "station_screen.h"
#include "station_settings.h"
#include "station_setup_screen.h"
#include "station_sht3x.h"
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
    SETUP_TIMEOUT_S = 10 * 60,
    UNCONFIGURED_RETRY_S = 3600,  // nothing can change until someone presses the button
    MIN_SLEEP_S = 60,
    DS3231_WAIT_MS = 1000,  // from power-on; its start-up time is not known (datasheet not read)
};

static RTC_DATA_ATTR station_weather_cache_t s_cache;
static RTC_DATA_ATTR int64_t s_last_sync_utc;
static RTC_DATA_ATTR bool s_rtc_suspect;  // the last write to the DS3231 failed
static RTC_DATA_ATTR bool s_setup_offered;  // since the last reset

static station_settings_t s_settings;
static uint8_t s_frame[HICHI_DISPLAY_FRAME_BYTES];

#ifdef CONFIG_STATION_FORCE_SETUP
static const bool FORCE_SETUP = true;
#else
static const bool FORCE_SETUP = false;
#endif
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

// The airport's report, when an airport is set, over Open-Meteo's current
// weather (docs/superpowers/specs/2026-12-03-airport-weather-design.md).
static void apply_airport(int64_t now, station_forecast_t *forecast)
{
    if (s_settings.airport[0] == '\0') {
        return;
    }
    char url[128];
    size_t length = 0;
    const esp_err_t err = station_metar_url(s_settings.airport, url, sizeof(url))
                              ? weather_fetch(url, s_body, sizeof(s_body), &length, HTTP_TIMEOUT_MS)
                              : ESP_ERR_INVALID_ARG;
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "airport: fetch failed (%s)", esp_err_to_name(err));
        return;
    }
    station_metar_t report;
    if (!station_metar_parse(s_body, length, s_settings.airport, now, &report)) {
        ESP_LOGW(TAG, "airport: report rejected");
        return;
    }
    station_metar_apply(&report, now, forecast);
    ESP_LOGI(TAG, "airport: %s %d C, report %d min old", s_settings.airport, report.temp_c,
             (int)((now - report.observed_utc) / 60));
}

static void fetch_weather(int64_t now)
{
    char url[512];
    if (!station_forecast_url(s_settings.latitude, s_settings.longitude, url, sizeof(url))) {
        ESP_LOGE(TAG, "weather: the coordinates are not usable");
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
    apply_airport(now, &forecast);
    s_cache = (station_weather_cache_t){.valid = true, .fetched_utc = now, .forecast = forecast};
}

// ds3231_ms: from station_bus_wait_ms().
static void report_bus(esp_err_t err, int ds3231_ms)
{
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "i2c: failed (%s)", esp_err_to_name(err));
        return;
    }
    const char *sht3x = "missing";
    if (station_bus_probe(STATION_SHT3X_ADDRESS)) {
        sht3x = "found at 0x44";
    } else if (station_bus_probe(STATION_SHT3X_ADDRESS_ALT)) {
        sht3x = "found at 0x45";
    }
    if (ds3231_ms >= 0) {
        ESP_LOGI(TAG, "i2c: sht3x=%s ds3231=found (answered %d ms after power-on)", sht3x,
                 ds3231_ms);
    } else {
        ESP_LOGI(TAG, "i2c: sht3x=%s ds3231=missing", sht3x);
    }
}

// Hardware test: do the two modules disturb each other on the shared bus?
static void soak_bus(const station_i2c_t *bus)
{
    const int reads = CONFIG_STATION_BUS_SOAK_READS;
    int sht3x_errors = 0, ds3231_errors = 0, ds3231_stopped = 0;
    int64_t first_utc = 0, first_us = 0;
    for (int i = 0; i < reads; ++i) {
        station_indoor_t indoor;
        int64_t utc = 0;
        sht3x_errors += station_sht3x_read(bus, 0, &indoor) != STATION_SHT3X_OK;
        const station_rtc_status_t rtc = station_ds3231_read(bus, &utc);
        const int64_t now_us = esp_timer_get_time();
        if (rtc == STATION_RTC_STOPPED) {
            ++ds3231_stopped;  // proves an answer, but not its content
        } else if (rtc != STATION_RTC_OK) {
            ++ds3231_errors;
        } else if (first_utc == 0) {
            first_utc = utc;
            first_us = now_us;
        } else if (!station_clock_advance_ok(first_utc, utc, (now_us - first_us) / 1000000)) {
            ++ds3231_errors;
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
    if (reads > 0) {
        ESP_LOGI(TAG, "soak: %d reads, sht3x errors %d, ds3231 errors %d, ds3231 stopped %d", reads,
                 sht3x_errors, ds3231_errors, ds3231_stopped);
    }
}

static void read_indoor(const station_i2c_t *bus, station_indoor_t *indoor)
{
    const station_sht3x_status_t status =
        station_sht3x_read(bus, s_settings.temp_offset_c10, indoor);
    if (status == STATION_SHT3X_OK) {
        const int magnitude = indoor->temp_c10 < 0 ? -indoor->temp_c10 : indoor->temp_c10;
        ESP_LOGI(TAG, "indoor: %s%d.%d C, %u %%", indoor->temp_c10 < 0 ? "-" : "", magnitude / 10,
                 magnitude % 10, indoor->humidity_pct);
    } else {
        ESP_LOGW(TAG, "indoor: unavailable (%s)", station_sht3x_status_text(status));
    }
}

// Sets the system clock from the DS3231 when that can be believed (spec 5.3).
static station_clock_t read_clock(const station_i2c_t *bus, station_rtc_status_t *rtc)
{
    int64_t rtc_utc = 0;
    *rtc = station_ds3231_read(bus, &rtc_utc);
    struct timeval before;
    gettimeofday(&before, NULL);
    const station_clock_t clock =
        station_clock_decide(*rtc, rtc_utc, s_rtc_suspect, before.tv_sec, s_last_sync_utc);
    const char *const why =
        *rtc == STATION_RTC_OK ? "not believed" : station_rtc_status_text(*rtc);
    switch (clock.source) {
    case STATION_CLOCK_RTC: {
        const struct timeval set = {.tv_sec = (time_t)clock.utc_s};
        settimeofday(&set, NULL);
        if (station_clock_valid(before.tv_sec)) {
            const long long off_ms = (clock.utc_s - (int64_t)before.tv_sec) * 1000LL -
                                     before.tv_usec / 1000;
            ESP_LOGI(TAG, "clock: ds3231 (system clock was off by %lld ms)", off_ms);
        } else {
            ESP_LOGI(TAG, "clock: ds3231");
        }
        break;
    }
    case STATION_CLOCK_SYSTEM:
        ESP_LOGW(TAG, "clock: system (ds3231 %s)", why);
        break;
    default:
        ESP_LOGW(TAG, "clock: unknown (ds3231 %s)", why);
        break;
    }
    return clock;
}

static void set_ds3231(const station_i2c_t *bus)
{
    struct timeval now;
    gettimeofday(&now, NULL);
    const int64_t nearest = (int64_t)now.tv_sec + (now.tv_usec >= 500000 ? 1 : 0);
    s_rtc_suspect = !station_ds3231_write(bus, nearest);
    if (!s_rtc_suspect) {
        ESP_LOGI(TAG, "clock: ds3231 set");
    } else {
        ESP_LOGW(TAG, "clock: ds3231 set failed");
    }
}

// Wi-Fi, time and weather. The radio is off when this returns.
static void go_online(const station_i2c_t *bus, station_rtc_status_t rtc, bool sync_now)
{
    if (!station_settings_configured(&s_settings)) {
        ESP_LOGW(TAG, "wifi: not set up (hold the button for 3 seconds)");
        return;
    }
    int elapsed_ms = 0, rssi = 0;
    esp_err_t err = wifi_link_up(s_settings.ssid, s_settings.password, WIFI_TIMEOUT_MS,
                                 &elapsed_ms, &rssi);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "wifi: failed (%s)", esp_err_to_name(err));
        wifi_link_down();
        return;
    }
    ESP_LOGI(TAG, "wifi: connected in %d ms, signal %d dBm", elapsed_ms, rssi);
    if (sync_now) {
        // How far the clock was off: the DS3231's drift since the last sync, or
        // the ESP32's own when there is no DS3231.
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
            if (rtc != STATION_RTC_ABSENT) {
                set_ds3231(bus);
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

// True when the frame is on the panel.
static bool update_display(const station_indoor_t *indoor)
{
    hichi_display_outcome_t outcome = HICHI_DISPLAY_UNCHANGED;
    const int64_t start = esp_timer_get_time();
    // The panel is rated 0..40 C; the driver defers outside that (spec 5.4). The
    // display offset is cosmetic, so the limit looks at the sensor's own reading:
    // a mistyped offset must not freeze the screen.
    const hichi_display_options_t options = {
        .temperature_known = indoor->available,
        .temperature_c =
            (float)station_indoor_sensor_c10(indoor, s_settings.temp_offset_c10) / 10.0f,
    };
    const esp_err_t err = hichi_display_update(s_frame, sizeof(s_frame), &options, &outcome);
    const long long ms = (esp_timer_get_time() - start) / 1000;
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "display: %s in %lld ms", outcome_text(outcome), ms);
    } else {
        ESP_LOGE(TAG, "display: failed (%s)", esp_err_to_name(err));
    }
    return err == ESP_OK && outcome != HICHI_DISPLAY_DEFERRED_TEMPERATURE;
}

static void sleep_for(int64_t seconds)
{
    if (seconds < MIN_SLEEP_S) {
        seconds = MIN_SLEEP_S;
    }
    station_bus_power_off();
    button_wake_arm();
    esp_sleep_enable_timer_wakeup((uint64_t)seconds * 1000000ULL);
    esp_deep_sleep_start();
}

// Shows the access point's credentials and waits for the phone. Returns only
// when nothing was saved.
static void run_setup(const station_indoor_t *indoor)
{
    static const station_power_t power = {.external = true};  // USB prototype (spec 7)
    uint8_t random[14];
    char ssid[11], password[11];
    // The radio is off, so the entropy source must be switched on first.
    bootloader_random_enable();
    esp_fill_random(random, sizeof(random));
    bootloader_random_disable();
    station_setup_credentials(random, ssid, password);
    memset(random, 0, sizeof(random));
    station_setup_screen_draw(ssid, password, "http://192.168.4.1", &power, s_frame);
    s_setup_offered = true;
    if (!update_display(indoor)) {
        // Nobody could read the password of a network that would be open now.
        ESP_LOGE(TAG, "setup: the screen could not be shown, not opening the network");
        memset(password, 0, sizeof(password));
        return;
    }
    const esp_err_t err = setup_portal_run(ssid, password, &s_settings, SETUP_TIMEOUT_S);
    memset(password, 0, sizeof(password));
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "setup: saved, restarting");
        vTaskDelay(pdMS_TO_TICKS(200));  // lets the log out
        esp_restart();
    }
    if (err == ESP_ERR_TIMEOUT) {
        ESP_LOGI(TAG, "setup: timeout");
    } else {
        ESP_LOGE(TAG, "setup: failed (%s)", esp_err_to_name(err));
    }
}

void app_main(void)
{
    // The modules may be powered from GPIO0: switch them on first, so that they
    // start up while the button is read.
    station_bus_power_on();
    const station_button_t button = button_wake_check();
    station_i2c_t bus;
    const esp_err_t bus_err = station_bus_open(&bus);
    // Before the USB wait, so that the log shows how long the DS3231 takes.
    const int ds3231_ms =
        bus_err == ESP_OK ? station_bus_wait_ms(STATION_DS3231_ADDRESS, DS3231_WAIT_MS) : -1;
    // Give native USB time to reconnect so the log can be read.
    vTaskDelay(pdMS_TO_TICKS(3000));
    const esp_err_t settings = settings_store_load(&s_settings);
    if (settings == ESP_ERR_NOT_FOUND) {
        ESP_LOGI(TAG, "settings: none");
    } else if (settings != ESP_OK) {
        ESP_LOGW(TAG, "settings: using the defaults (%s)", esp_err_to_name(settings));
    }
    report_bus(bus_err, ds3231_ms);
    soak_bus(&bus);
    station_indoor_t indoor;
    read_indoor(&bus, &indoor);  // before Wi-Fi warms the board
    station_rtc_status_t rtc;
    const station_clock_t clock = read_clock(&bus, &rtc);
    const uint32_t causes = esp_sleep_get_wakeup_causes();
    const bool timer = (causes & (1u << ESP_SLEEP_WAKEUP_TIMER)) != 0;
    const char *const cause = button != STATION_BUTTON_NONE ? "button" : timer ? "timer" : "reset";
    int64_t now = time(NULL);
    if (station_clock_valid(now)) {
        const station_local_t t = station_local_from_utc(now);
        ESP_LOGI(TAG, "wake: cause=%s local=%04d-%02u-%02u %02u:%02u:%02u", cause,
                 t.date.year, t.date.month, t.date.day, t.hour, t.minute, t.second);
    } else {
        ESP_LOGI(TAG, "wake: cause=%s, clock not set", cause);
    }

    const bool first_setup = !station_settings_configured(&s_settings) && !s_setup_offered;
    if (first_setup || button == STATION_BUTTON_LONG || FORCE_SETUP) {
        run_setup(&indoor);  // returns when nobody saved
        now = time(NULL);
    }

    const station_hours_t hours = {s_settings.start_hour, s_settings.end_hour};
    // The ESP32's sleep timer tends to be early; the screen should show the hour.
    const int wait_s = timer && station_clock_valid(now) ? station_early_wake_wait_s(now, hours) : 0;
    if (wait_s > 0) {
        ESP_LOGI(TAG, "wake: early, waiting %d s", wait_s);
        vTaskDelay(pdMS_TO_TICKS(wait_s * 1000));
    }

    go_online(&bus, rtc, clock.sync_now);
    station_bus_close();
    now = time(NULL);
    const station_power_t power = {.external = true};  // USB prototype (spec 7)

    if (!station_clock_valid(now)) {
        const bool configured = station_settings_configured(&s_settings);
        const int retry_s = configured ? CLOCK_RETRY_S : UNCONFIGURED_RETRY_S;
        station_clock_not_set_draw(configured, &power, s_frame);
        update_display(&indoor);
        ESP_LOGI(TAG, "sleep: clock not set, next try in %d s", retry_s);
        sleep_for(retry_s);
    }

    const station_next_t next = station_next_wake(now, hours);
    const station_local_t local = station_local_from_utc(now);
    station_screen_t screen;
    memset(&screen, 0, sizeof(screen));
    screen.today = local.date;
    screen.hour = local.hour;
    screen.minute = local.minute;
    station_weather_build(&s_cache, now, next.last_of_day, s_settings.place, &screen.weather);
    screen.indoor = indoor;
    screen.power = power;
    screen.holiday_mask = s_settings.holiday_mask;
    screen.birthdays = s_settings.birthdays;
    screen.birthday_count = s_settings.birthday_count;
    station_screen_draw(&screen, s_frame);
    update_display(&indoor);

    const station_local_t wake = station_local_from_utc(next.wake_utc);
    const int64_t seconds = next.wake_utc - (int64_t)time(NULL);
    ESP_LOGI(TAG, "sleep: next wake %02u:%02u (%lld s)%s", wake.hour, wake.minute, (long long)seconds,
             next.last_of_day ? ", evening screen" : "");
    sleep_for(seconds);
}
