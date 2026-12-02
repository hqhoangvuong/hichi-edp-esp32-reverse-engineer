#include "time_sync.h"

#include "esp_log.h"
#include "esp_netif_sntp.h"
#include "esp_sntp.h"
#include "freertos/FreeRTOS.h"

static const char *const TAG = "station";

static const char *const SERVERS[] = {"pool.ntp.org", "time.cloudflare.com", "time.google.com"};
enum { ATTEMPTS = sizeof(SERVERS) / sizeof(SERVERS[0]) };

esp_err_t time_sync(int attempt_ms)
{
    esp_err_t err = ESP_FAIL;
    for (int i = 0; i < ATTEMPTS && err != ESP_OK; ++i) {
        const esp_sntp_config_t config = ESP_NETIF_SNTP_DEFAULT_CONFIG(SERVERS[i]);
        err = esp_netif_sntp_init(&config);
        if (err == ESP_OK) {
            err = esp_netif_sntp_sync_wait(pdMS_TO_TICKS(attempt_ms));
        }
        if (err == ESP_OK) {
            ESP_LOGI(TAG, "time: answer from %s on attempt %d", SERVERS[i], i + 1);
        } else {
            const ip_addr_t *const address = esp_sntp_getserver(0);
            ESP_LOGW(TAG, "time: attempt %d, %s: %s, name %s", i + 1, SERVERS[i],
                     esp_err_to_name(err),
                     address != NULL && !ip_addr_isany(address) ? "resolved" : "not resolved");
        }
        esp_netif_sntp_deinit();
    }
    return err;
}
