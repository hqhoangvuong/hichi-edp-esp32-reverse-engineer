#include "wifi_link.h"

#include <stdbool.h>
#include <string.h>

#include "esp_attr.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"

#define CONNECTED_BIT BIT0
#define FAILED_BIT BIT1

// Access point of the last successful connection, for a fast reconnect.
static RTC_DATA_ATTR uint8_t s_last_bssid[6];
static RTC_DATA_ATTR uint8_t s_last_channel;  // 0: none yet

static EventGroupHandle_t s_events;
static bool s_netif_ready, s_wifi_ready;

static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    (void)data;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        xEventGroupSetBits(s_events, FAILED_BIT);
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        xEventGroupSetBits(s_events, CONNECTED_BIT);
    }
}

static esp_err_t prepare(void)
{
    if (!s_netif_ready) {
        s_events = xEventGroupCreate();
        if (s_events == NULL) {
            return ESP_ERR_NO_MEM;
        }
        ESP_ERROR_CHECK(esp_netif_init());
        const esp_err_t err = esp_event_loop_create_default();
        if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
            return err;
        }
        esp_netif_create_default_wifi_sta();
        ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED,
                                                   on_event, NULL));
        ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, NULL));
        s_netif_ready = true;
    }
    if (!s_wifi_ready) {
        // The Wi-Fi library prints the network name and the router's MAC at
        // INFO ("connected with ..."), and the IP handler prints the LAN
        // address: keep both out of the log.
        esp_log_level_set("wifi", ESP_LOG_WARN);
        esp_log_level_set("esp_netif_handlers", ESP_LOG_WARN);
        wifi_init_config_t config = WIFI_INIT_CONFIG_DEFAULT();
        config.nvs_enable = 0;  // never read the stock firmware's saved Wi-Fi settings
        esp_err_t err = esp_wifi_init(&config);
        if (err == ESP_OK) {
            err = esp_wifi_set_storage(WIFI_STORAGE_RAM);
        }
        if (err == ESP_OK) {
            err = esp_wifi_set_mode(WIFI_MODE_STA);
        }
        if (err == ESP_OK) {
            err = esp_wifi_start();
        }
        if (err == ESP_OK) {
            // The default (modem sleep) lets the access point hold packets for us;
            // a single lost UDP reply fails a time sync. The radio is off anyway
            // between wakes.
            err = esp_wifi_set_ps(WIFI_PS_NONE);
        }
        if (err != ESP_OK) {
            return err;
        }
        s_wifi_ready = true;
    }
    return ESP_OK;
}

static esp_err_t attempt(const char *ssid, const char *password, bool fast, int timeout_ms)
{
    wifi_config_t config;
    memset(&config, 0, sizeof(config));
    strncpy((char *)config.sta.ssid, ssid, sizeof(config.sta.ssid));
    strncpy((char *)config.sta.password, password, sizeof(config.sta.password));
    // Do not fall back to an open network that happens to use the same name.
    config.sta.threshold.authmode = password[0] != '\0' ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
    if (fast) {
        config.sta.channel = s_last_channel;
        config.sta.bssid_set = true;
        memcpy(config.sta.bssid, s_last_bssid, sizeof(s_last_bssid));
    } else {
        config.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
    }
    esp_err_t err = esp_wifi_set_config(WIFI_IF_STA, &config);
    if (err != ESP_OK) {
        return err;
    }
    xEventGroupClearBits(s_events, CONNECTED_BIT | FAILED_BIT);
    err = esp_wifi_connect();
    if (err != ESP_OK) {
        return err;
    }
    const EventBits_t bits = xEventGroupWaitBits(s_events, CONNECTED_BIT | FAILED_BIT, pdTRUE,
                                                 pdFALSE, pdMS_TO_TICKS(timeout_ms));
    if (bits & CONNECTED_BIT) {
        return ESP_OK;
    }
    esp_wifi_disconnect();
    return bits & FAILED_BIT ? ESP_FAIL : ESP_ERR_TIMEOUT;
}

esp_err_t wifi_link_up(const char *ssid, const char *password, int timeout_ms, int *elapsed_ms,
                       int *rssi)
{
    if (rssi != NULL) {
        *rssi = 0;
    }
    const int64_t start = esp_timer_get_time();
    if (ssid == NULL || ssid[0] == '\0') {
        return ESP_ERR_INVALID_ARG;
    }
    esp_err_t err = prepare();
    if (err == ESP_OK) {
        err = ESP_FAIL;
        if (s_last_channel != 0) {
            err = attempt(ssid, password, true, timeout_ms / 2);
        }
        if (err != ESP_OK) {
            const int spent = (int)((esp_timer_get_time() - start) / 1000);
            err = attempt(ssid, password, false, timeout_ms > spent ? timeout_ms - spent : 1);
        }
    }
    if (err == ESP_OK) {
        wifi_ap_record_t ap;
        if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK) {
            memcpy(s_last_bssid, ap.bssid, sizeof(s_last_bssid));
            s_last_channel = ap.primary;
            if (rssi != NULL) {
                *rssi = ap.rssi;
            }
        }
    } else {
        s_last_channel = 0;  // scan next time
    }
    if (elapsed_ms != NULL) {
        *elapsed_ms = (int)((esp_timer_get_time() - start) / 1000);
    }
    return err;
}

void wifi_link_down(void)
{
    if (s_wifi_ready) {
        esp_wifi_disconnect();
        esp_wifi_stop();
        esp_wifi_deinit();
        s_wifi_ready = false;
    }
}
