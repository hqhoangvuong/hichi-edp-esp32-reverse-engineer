#include "weather_fetch.h"

#include "esp_crt_bundle.h"
#include "esp_http_client.h"

esp_err_t weather_fetch(const char *url, char *body, size_t size, size_t *length, int timeout_ms)
{
    if (size < 2) {
        return ESP_ERR_INVALID_ARG;
    }
    const esp_http_client_config_t config = {
        .url = url,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .timeout_ms = timeout_ms,
        .user_agent = "hichi-station",
        .max_redirection_count = 1,
    };
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client == NULL) {
        return ESP_ERR_NO_MEM;
    }
    esp_err_t err = esp_http_client_open(client, 0);
    size_t total = 0;
    if (err == ESP_OK) {
        esp_http_client_fetch_headers(client);
        if (esp_http_client_get_status_code(client) != 200) {
            err = ESP_FAIL;
        }
    }
    while (err == ESP_OK && total < size - 1) {
        const int n = esp_http_client_read(client, body + total, (int)(size - 1 - total));
        if (n < 0) {
            err = ESP_FAIL;
        } else if (n == 0) {
            break;
        } else {
            total += (size_t)n;
        }
    }
    if (err == ESP_OK && total == size - 1) {
        char extra;
        if (esp_http_client_read(client, &extra, 1) > 0) {
            err = ESP_ERR_INVALID_SIZE;
        }
    }
    body[err == ESP_OK ? total : 0] = '\0';
    *length = err == ESP_OK ? total : 0;
    esp_http_client_close(client);
    esp_http_client_cleanup(client);
    return err;
}
