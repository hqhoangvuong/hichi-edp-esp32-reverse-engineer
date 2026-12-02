#include "settings_store.h"

#include <stdbool.h>
#include <string.h>

#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"

static const char *const TAG = "station";
static const char *const NAMESPACE = "station";
static const char *const KEY = "cfg";

// Not on the stack: the caller may be the small web-server task.
static uint8_t s_blob[STATION_SETTINGS_BLOB_MAX];
static uint8_t s_check[STATION_SETTINGS_BLOB_MAX];

static esp_err_t read_blob(uint8_t *out, size_t *len)
{
    nvs_handle_t nvs;
    esp_err_t err = nvs_flash_init();  // never followed by an erase
    if (err != ESP_OK) {
        return err;
    }
    err = nvs_open(NAMESPACE, NVS_READONLY, &nvs);
    if (err == ESP_OK) {
        err = nvs_get_blob(nvs, KEY, out, len);
        nvs_close(nvs);
    }
    return err == ESP_ERR_NVS_NOT_FOUND ? ESP_ERR_NOT_FOUND : err;
}

esp_err_t settings_store_load(station_settings_t *out)
{
    station_settings_default(out);
    size_t len = sizeof(s_blob);
    const esp_err_t err = read_blob(s_blob, &len);
    if (err != ESP_OK) {
        return err;
    }
    station_settings_t loaded;
    if (!station_settings_decode(s_blob, len, &loaded)) {
        return ESP_ERR_INVALID_STATE;
    }
    *out = loaded;
    return ESP_OK;
}

static esp_err_t write_blob(size_t len)
{
    nvs_handle_t nvs;
    esp_err_t err = nvs_flash_init();
    if (err != ESP_OK) {
        return err;
    }
    err = nvs_open(NAMESPACE, NVS_READWRITE, &nvs);
    if (err != ESP_OK) {
        return err;
    }
    err = nvs_set_blob(nvs, KEY, s_blob, len);
    if (err == ESP_OK) {
        err = nvs_commit(nvs);
    }
    nvs_close(nvs);
    return err;
}

esp_err_t settings_store_save(const station_settings_t *s)
{
    const size_t len = station_settings_encode(s, s_blob, sizeof(s_blob));
    if (len == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    esp_err_t err = write_blob(len);
    size_t check_len = sizeof(s_check);
    if (err == ESP_OK) {
        err = read_blob(s_check, &check_len);
    }
    if (err == ESP_OK && (check_len != len || memcmp(s_blob, s_check, len) != 0)) {
        err = ESP_ERR_INVALID_STATE;
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "settings: save failed (%s)", esp_err_to_name(err));
        return err;
    }
    nvs_stats_t stats;
    if (nvs_get_stats(NULL, &stats) == ESP_OK) {
        ESP_LOGI(TAG, "settings: saved, %u of %u NVS entries free", (unsigned)stats.free_entries,
                 (unsigned)stats.total_entries);
    } else {
        ESP_LOGI(TAG, "settings: saved");
    }
    return ESP_OK;
}
