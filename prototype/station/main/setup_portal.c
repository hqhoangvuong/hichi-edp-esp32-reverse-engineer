#include "setup_portal.h"

#include <stdbool.h>
#include <string.h>

#include "esp_event.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "settings_store.h"
#include "station_dns.h"
#include "station_setup_form.h"
#include "station_setup_page.h"

static const char *const TAG = "station";

enum {
    AP_CHANNEL = 6,
    AP_CLIENTS = 2,
    DNS_PORT = 53,
    DNS_PACKET_MAX = 512,
    DNS_POLL_MS = 500,
    DNS_STOP_WAIT_MS = 2000,
    DNS_STACK = 4096,
    HTTP_STACK = 8192,
    RECEIVE_RETRIES = 5,
    HTTP_SOCKETS = 5,  // with its 3 internal ones and the DNS socket within LWIP_MAX_SOCKETS
    CLOSE_WAIT_MS = 1500,  // lets the phone receive the last answer
};

static const char CAPTIVE_URI[] = "http://192.168.4.1";

// The web server handles one request at a time.
static char s_page[STATION_PAGE_MAX];
static char s_body[STATION_FORM_MAX + 1];
static station_settings_t s_new;
static station_setup_values_t s_values;
static const station_settings_t *s_current;
static SemaphoreHandle_t s_saved, s_dns_stopped;
static volatile bool s_dns_run;

// ---- web server ----

static esp_err_t send_html(httpd_req_t *req, const char *status, const char *html, size_t len)
{
    httpd_resp_set_status(req, status);
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, html, (ssize_t)len);
}

static esp_err_t send_page(httpd_req_t *req, const char *status, const char *error)
{
    const size_t len = station_setup_page_render(&s_values, error, s_page, sizeof(s_page));
    if (len == 0) {
        return httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "The page does not fit.");
    }
    return send_html(req, status, s_page, len);
}

static esp_err_t get_page(httpd_req_t *req)
{
    station_setup_values_from_settings(s_current, &s_values);
    return send_page(req, "200 OK", NULL);
}

// The whole body, or a negative number.
static int receive_body(httpd_req_t *req)
{
    const size_t total = req->content_len;
    size_t got = 0;
    int retries = 0;
    while (got < total) {
        const int n = httpd_req_recv(req, s_body + got, total - got);
        if (n == HTTPD_SOCK_ERR_TIMEOUT && ++retries <= RECEIVE_RETRIES) {
            continue;
        }
        if (n <= 0) {
            return -1;
        }
        got += (size_t)n;
    }
    s_body[got] = '\0';
    return (int)got;
}

static esp_err_t post_save(httpd_req_t *req)
{
    if (req->content_len > STATION_FORM_MAX) {
        return send_html(req, "413 Content Too Large", "The form is too long.", HTTPD_RESP_USE_STRLEN);
    }
    const int len = receive_body(req);
    if (len < 0) {
        return ESP_FAIL;  // closes the connection
    }
    char error[96] = "";
    if (!station_setup_form_apply(s_body, (size_t)len, s_current, &s_new, error, sizeof(error))) {
        station_setup_values_from_form(s_body, (size_t)len, &s_values);
        memset(s_body, 0, sizeof(s_body));
        return send_page(req, "400 Bad Request", error);
    }
    memset(s_body, 0, sizeof(s_body));
    if (settings_store_save(&s_new) != ESP_OK) {
        station_setup_values_from_settings(&s_new, &s_values);
        return send_page(req, "500 Internal Server Error",
                         "Saving failed. The station could not store the settings.");
    }
    const size_t page_len = station_setup_saved_render(s_page, sizeof(s_page));
    const esp_err_t err = send_html(req, "200 OK", s_page, page_len);
    xSemaphoreGive(s_saved);
    return err;
}

// Phones probe their own addresses; the page opens when they are redirected.
// iOS wants a body with the redirect.
static esp_err_t redirect(httpd_req_t *req, httpd_err_code_t error)
{
    (void)error;
    httpd_resp_set_status(req, "303 See Other");
    httpd_resp_set_hdr(req, "Location", "/");
    return httpd_resp_send(req, "Opening the setup page.", HTTPD_RESP_USE_STRLEN);
}

static esp_err_t start_server(httpd_handle_t *server)
{
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.stack_size = HTTP_STACK;
    config.max_open_sockets = HTTP_SOCKETS;
    config.lru_purge_enable = true;
    esp_err_t err = httpd_start(server, &config);
    if (err != ESP_OK) {
        return err;
    }
    const httpd_uri_t page = {.uri = "/", .method = HTTP_GET, .handler = get_page};
    const httpd_uri_t save = {.uri = "/save", .method = HTTP_POST, .handler = post_save};
    err = httpd_register_uri_handler(*server, &page);
    if (err == ESP_OK) {
        err = httpd_register_uri_handler(*server, &save);
    }
    if (err == ESP_OK) {
        err = httpd_register_err_handler(*server, HTTPD_404_NOT_FOUND, redirect);
    }
    return err;
}

// ---- DNS ----

static void dns_task(void *arg)
{
    const int sock = (int)(intptr_t)arg;
    static uint8_t query[DNS_PACKET_MAX], reply[DNS_PACKET_MAX];
    const uint8_t address[4] = {192, 168, 4, 1};
    while (s_dns_run) {
        struct sockaddr_in from;
        socklen_t from_len = sizeof(from);
        const ssize_t n = recvfrom(sock, query, sizeof(query), 0, (struct sockaddr *)&from, &from_len);
        if (n <= 0) {
            continue;  // the receive timeout
        }
        const size_t len = station_dns_reply(query, (size_t)n, address, reply, sizeof(reply));
        if (len > 0) {
            sendto(sock, reply, len, 0, (struct sockaddr *)&from, from_len);
        }
    }
    close(sock);
    xSemaphoreGive(s_dns_stopped);
    vTaskDelete(NULL);
}

static esp_err_t start_dns(void)
{
    const int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (sock < 0) {
        return ESP_FAIL;
    }
    const struct timeval timeout = {.tv_sec = 0, .tv_usec = DNS_POLL_MS * 1000};
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    const struct sockaddr_in local = {
        .sin_family = AF_INET,
        .sin_port = htons(DNS_PORT),
        .sin_addr.s_addr = htonl(INADDR_ANY),
    };
    if (bind(sock, (const struct sockaddr *)&local, sizeof(local)) != 0) {
        close(sock);
        return ESP_FAIL;
    }
    s_dns_run = true;
    if (xTaskCreate(dns_task, "dns", DNS_STACK, (void *)(intptr_t)sock, 5, NULL) != pdPASS) {
        s_dns_run = false;
        close(sock);
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

static void stop_dns(void)
{
    if (s_dns_run) {
        s_dns_run = false;
        xSemaphoreTake(s_dns_stopped, pdMS_TO_TICKS(DNS_STOP_WAIT_MS));
    }
}

// ---- access point ----

static void quiet_logs(void)
{
    // These would print the phone's MAC address, the network name or the URI.
    static const char *const TAGS[] = {"wifi",       "esp_netif_lwip", "esp_netif_handlers",
                                       "httpd",      "httpd_uri",      "httpd_txrx",
                                       "httpd_parse", "httpd_sess"};
    for (size_t i = 0; i < sizeof(TAGS) / sizeof(TAGS[0]); ++i) {
        esp_log_level_set(TAGS[i], i < 3 ? ESP_LOG_WARN : ESP_LOG_ERROR);
    }
}

static esp_err_t start_access_point(esp_netif_t **netif, const char *ssid, const char *password)
{
    quiet_logs();
    esp_err_t err = esp_netif_init();
    if (err == ESP_OK) {
        err = esp_event_loop_create_default();
        if (err == ESP_ERR_INVALID_STATE) {
            err = ESP_OK;  // it already runs
        }
    }
    if (err != ESP_OK) {
        return err;
    }
    *netif = esp_netif_create_default_wifi_ap();
    if (*netif == NULL) {
        return ESP_ERR_NO_MEM;
    }
    wifi_init_config_t config = WIFI_INIT_CONFIG_DEFAULT();
    config.nvs_enable = 0;
    err = esp_wifi_init(&config);
    if (err == ESP_OK) {
        err = esp_wifi_set_storage(WIFI_STORAGE_RAM);
    }
    if (err == ESP_OK) {
        err = esp_wifi_set_mode(WIFI_MODE_AP);
    }
    wifi_config_t ap = {
        .ap = {
            .channel = AP_CHANNEL,
            .authmode = WIFI_AUTH_WPA2_PSK,
            .max_connection = AP_CLIENTS,
        },
    };
    strncpy((char *)ap.ap.ssid, ssid, sizeof(ap.ap.ssid) - 1);
    strncpy((char *)ap.ap.password, password, sizeof(ap.ap.password) - 1);
    if (err == ESP_OK) {
        err = esp_wifi_set_config(WIFI_IF_AP, &ap);
    }
    memset(&ap, 0, sizeof(ap));
    if (err == ESP_OK) {
        err = esp_wifi_start();
    }
    if (err == ESP_OK) {
        // Tells newer phones where the page is.
        esp_netif_dhcps_stop(*netif);
        esp_netif_dhcps_option(*netif, ESP_NETIF_OP_SET, ESP_NETIF_CAPTIVEPORTAL_URI,
                               (void *)CAPTIVE_URI, strlen(CAPTIVE_URI));
        err = esp_netif_dhcps_start(*netif);
        if (err == ESP_ERR_ESP_NETIF_DHCP_ALREADY_STARTED) {
            err = ESP_OK;
        }
    }
    return err;
}

static void stop_access_point(esp_netif_t *netif)
{
    esp_wifi_stop();
    esp_wifi_deinit();
    if (netif != NULL) {
        esp_netif_destroy_default_wifi(netif);
    }
}

esp_err_t setup_portal_run(const char *ssid, const char *password, const station_settings_t *current,
                           int timeout_s)
{
    s_current = current;
    if (s_saved == NULL) {
        s_saved = xSemaphoreCreateBinary();
        s_dns_stopped = xSemaphoreCreateBinary();
    }
    if (s_saved == NULL || s_dns_stopped == NULL) {
        return ESP_ERR_NO_MEM;
    }
    xSemaphoreTake(s_saved, 0);  // nothing left over from an earlier run
    esp_netif_t *netif = NULL;
    httpd_handle_t server = NULL;
    esp_err_t err = start_access_point(&netif, ssid, password);
    if (err == ESP_OK) {
        err = start_dns();
    }
    if (err == ESP_OK) {
        err = start_server(&server);
    }
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "setup: access point up");
        err = xSemaphoreTake(s_saved, pdMS_TO_TICKS(timeout_s * 1000)) == pdTRUE ? ESP_OK
                                                                                 : ESP_ERR_TIMEOUT;
        vTaskDelay(pdMS_TO_TICKS(err == ESP_OK ? CLOSE_WAIT_MS : 0));
    }
    if (server != NULL) {
        httpd_stop(server);
    }
    // A save that finished while the time ran out counts.
    if (err == ESP_ERR_TIMEOUT && xSemaphoreTake(s_saved, 0) == pdTRUE) {
        err = ESP_OK;
    }
    stop_dns();
    stop_access_point(netif);
    memset(s_body, 0, sizeof(s_body));
    memset(&s_new, 0, sizeof(s_new));
    memset(&s_values, 0, sizeof(s_values));
    return err;
}
