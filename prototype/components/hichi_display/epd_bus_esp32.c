#include "epd_bus_esp32.h"

#include <string.h>

#include "driver/gpio.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define PIN_BOARD_ENABLE GPIO_NUM_3
#define PIN_SCK GPIO_NUM_4
#define PIN_MOSI GPIO_NUM_5
#define PIN_DC GPIO_NUM_6
#define PIN_RESET GPIO_NUM_7
#define PIN_BUSY GPIO_NUM_8
#define PIN_CS GPIO_NUM_10

enum {
    SPI_HZ = 4 * 1000 * 1000,
    // Streams are sent in chunks with CS held low. Stock sends byte by byte,
    // so gaps between chunks are within the observed protocol.
    CHUNK_BYTES = 4096,
};

static const char *const TAG = "hichi_epd";

static int record(hichi_epd_esp32_t *dev, esp_err_t error)
{
    if (error != ESP_OK && dev->last_error == ESP_OK) {
        dev->last_error = error;
    }
    return error == ESP_OK ? 0 : -1;
}

static esp_err_t send(hichi_epd_esp32_t *dev, const uint8_t *bytes, size_t count)
{
    spi_transaction_t transaction = {
        .length = count * 8,
    };
    if (count <= 4) {
        transaction.flags = SPI_TRANS_USE_TXDATA;
        memcpy(transaction.tx_data, bytes, count);
    } else {
        transaction.tx_buffer = bytes;
    }
    return spi_device_polling_transmit(dev->spi, &transaction);
}

static int framed_byte(hichi_epd_esp32_t *dev, int dc, uint8_t value)
{
    gpio_set_level(PIN_DC, dc);
    gpio_set_level(PIN_CS, 0);
    const esp_err_t result = send(dev, &value, 1);
    gpio_set_level(PIN_CS, 1);
    gpio_set_level(PIN_DC, 1);
    return record(dev, result);
}

static int bus_command(void *ctx, uint8_t command)
{
    return framed_byte(ctx, 0, command);
}

static int bus_data(void *ctx, uint8_t value)
{
    return framed_byte(ctx, 1, value);
}

static int bus_stream_begin(void *ctx)
{
    (void)ctx;
    gpio_set_level(PIN_DC, 1);
    gpio_set_level(PIN_CS, 0);
    return 0;
}

static int bus_stream_write(void *ctx, const uint8_t *bytes, size_t count)
{
    hichi_epd_esp32_t *dev = ctx;
    while (count > 0) {
        const size_t chunk = count < CHUNK_BYTES ? count : CHUNK_BYTES;
        // Copy so callers may pass flash or non-DMA memory.
        memcpy(dev->bounce, bytes, chunk);
        const esp_err_t result = send(dev, dev->bounce, chunk);
        if (result != ESP_OK) {
            return record(dev, result);
        }
        bytes += chunk;
        count -= chunk;
    }
    return 0;
}

static int bus_stream_end(void *ctx)
{
    (void)ctx;
    gpio_set_level(PIN_CS, 1);
    return 0;
}

static void bus_set_reset(void *ctx, int level)
{
    (void)ctx;
    gpio_set_level(PIN_RESET, level);
}

static void bus_set_board_enable(void *ctx, int level)
{
    (void)ctx;
    gpio_set_level(PIN_BOARD_ENABLE, level);
}

static int bus_busy_level(void *ctx)
{
    (void)ctx;
    return gpio_get_level(PIN_BUSY);
}

static void bus_delay_ms(void *ctx, uint32_t milliseconds)
{
    (void)ctx;
    const TickType_t ticks = (milliseconds + portTICK_PERIOD_MS - 1) / portTICK_PERIOD_MS;
    // The first tick may arrive immediately, so wait one more to guarantee
    // at least the requested time.
    vTaskDelay(ticks + 1);
}

static int64_t bus_now_us(void *ctx)
{
    (void)ctx;
    return esp_timer_get_time();
}

static void bus_busy_report(void *ctx, const char *phase, uint32_t elapsed_ms, bool timed_out)
{
    (void)ctx;
    if (timed_out) {
        ESP_LOGE(TAG, "%s: BUSY stayed low for %lu ms", phase, (unsigned long)elapsed_ms);
    } else {
        ESP_LOGI(TAG, "%s: BUSY released after %lu ms", phase, (unsigned long)elapsed_ms);
    }
}

// gpio_config() reserves output pins until gpio_reset_pin(), and ESP-IDF 6.1
// warns "conflict found for GPIO[n]" when a reserved pin is configured again.
// Releasing on close would need gpio_reset_pin(), which turns on the pull-up
// and would lift GPIO3 (role unverified) after the stock firmware set it low.
// So the pins are configured once per boot. This flag and ESP-IDF's
// reservation mask are both ordinary RAM, so on the device they reset
// together on every boot, deep-sleep wake included.
static bool s_gpio_configured;

static esp_err_t setup_gpio(void)
{
    const gpio_config_t outputs = {
        .pin_bit_mask = (1ULL << PIN_BOARD_ENABLE) | (1ULL << PIN_CS) |
                        (1ULL << PIN_DC) | (1ULL << PIN_RESET),
        .mode = GPIO_MODE_OUTPUT,
    };
    const gpio_config_t busy_input = {
        .pin_bit_mask = 1ULL << PIN_BUSY,
        .mode = GPIO_MODE_INPUT,
    };
    // Set idle levels before the pins become outputs.
    esp_err_t result = gpio_set_level(PIN_CS, 1);
    if (result == ESP_OK) {
        result = gpio_set_level(PIN_DC, 1);
    }
    if (result == ESP_OK) {
        result = gpio_set_level(PIN_RESET, 1);
    }
    if (result == ESP_OK && !s_gpio_configured) {
        result = gpio_config(&outputs);
        if (result == ESP_OK) {
            result = gpio_config(&busy_input);
        }
        s_gpio_configured = result == ESP_OK;
    }
    return result;
}

esp_err_t hichi_epd_esp32_open(hichi_epd_esp32_t *dev)
{
    *dev = (hichi_epd_esp32_t){
        .bus = {
            .ctx = dev,
            .command = bus_command,
            .data = bus_data,
            .stream_begin = bus_stream_begin,
            .stream_write = bus_stream_write,
            .stream_end = bus_stream_end,
            .set_reset = bus_set_reset,
            .set_board_enable = bus_set_board_enable,
            .busy_level = bus_busy_level,
            .delay_ms = bus_delay_ms,
            .now_us = bus_now_us,
            .busy_report = bus_busy_report,
        },
    };
    esp_err_t result = setup_gpio();
    if (result != ESP_OK) {
        return result;
    }
    dev->bounce = heap_caps_malloc(CHUNK_BYTES, MALLOC_CAP_DMA);
    if (dev->bounce == NULL) {
        return ESP_ERR_NO_MEM;
    }
    const spi_bus_config_t bus = {
        .mosi_io_num = PIN_MOSI,
        .miso_io_num = -1,
        .sclk_io_num = PIN_SCK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .data4_io_num = -1,
        .data5_io_num = -1,
        .data6_io_num = -1,
        .data7_io_num = -1,
        .max_transfer_sz = CHUNK_BYTES,
    };
    const spi_device_interface_config_t device = {
        .mode = 0,
        .clock_speed_hz = SPI_HZ,
        .spics_io_num = -1,
        .queue_size = 1,
    };
    result = spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO);
    if (result != ESP_OK) {
        heap_caps_free(dev->bounce);
        dev->bounce = NULL;
        return result;
    }
    result = spi_bus_add_device(SPI2_HOST, &device, &dev->spi);
    if (result != ESP_OK) {
        spi_bus_free(SPI2_HOST);
        heap_caps_free(dev->bounce);
        dev->bounce = NULL;
        return result;
    }
    return ESP_OK;
}

esp_err_t hichi_epd_esp32_close(hichi_epd_esp32_t *dev)
{
    esp_err_t result = ESP_OK;
    if (dev->spi != NULL) {
        result = spi_bus_remove_device(dev->spi);
        dev->spi = NULL;
        const esp_err_t free_result = spi_bus_free(SPI2_HOST);
        if (result == ESP_OK) {
            result = free_result;
        }
    }
    heap_caps_free(dev->bounce);
    dev->bounce = NULL;
    return result;
}

esp_err_t hichi_epd_esp32_error(const hichi_epd_esp32_t *dev, int epd_error)
{
    switch (epd_error) {
    case HICHI_EPD_OK: return ESP_OK;
    case HICHI_EPD_ERR_ARG: return ESP_ERR_INVALID_ARG;
    case HICHI_EPD_ERR_TIMEOUT: return ESP_ERR_TIMEOUT;
    default: return dev->last_error != ESP_OK ? dev->last_error : ESP_FAIL;
    }
}
