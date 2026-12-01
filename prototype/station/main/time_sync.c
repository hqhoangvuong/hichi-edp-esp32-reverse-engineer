#include "time_sync.h"

#include "esp_netif_sntp.h"
#include "freertos/FreeRTOS.h"

esp_err_t time_sync(int timeout_ms)
{
    const esp_sntp_config_t config = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
    esp_err_t err = esp_netif_sntp_init(&config);
    if (err == ESP_OK) {
        err = esp_netif_sntp_sync_wait(pdMS_TO_TICKS(timeout_ms));
    }
    esp_netif_sntp_deinit();
    return err;
}
