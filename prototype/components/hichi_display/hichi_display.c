#include <stdint.h>
#include <string.h>

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "hichi_display.h"
#include "esp_err.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "sha/sha_core.h"

enum {
    BOARD_ENABLE = GPIO_NUM_3,
    DISPLAY_SCK = GPIO_NUM_4,
    DISPLAY_MOSI = GPIO_NUM_5,
    DISPLAY_DC = GPIO_NUM_6,
    DISPLAY_RESET = GPIO_NUM_7,
    DISPLAY_BUSY = GPIO_NUM_8,
    DISPLAY_CS = GPIO_NUM_10,
    BUSY_TIMEOUT_US = 50000000,
    DIGEST_BYTES = 32,
};

typedef struct {
    uint8_t command;
    uint8_t count;
    uint8_t data[9];
} register_write_t;

static const char *const TAG = "hichi_display";
static const char *const FRAME_KEY = "frame_sha256_v1";

// Recovered from stock firmware at 0x420158e8.
static const register_write_t init_registers[] = {
    {0x00, 2, {0x0f, 0x09}},
    {0x01, 6, {0x07, 0x00, 0x22, 0x78, 0x0a, 0x22}},
    {0x03, 3, {0x10, 0x54, 0x44}},
    {0x06, 3, {0x26, 0x26, 0x26}},
    {0x30, 1, {0x02}},
    {0x41, 1, {0x00}},
    {0x50, 1, {0x37}},
    {0x60, 2, {0x02, 0x02}},
    {0x61, 4, {0x01, 0x90, 0x01, 0x2c}},
    {0x65, 4, {0x00, 0x00, 0x00, 0x00}},
    {0x82, 1, {0xad}},
    {0xe7, 1, {0x1c}},
    {0xe3, 1, {0x22}},
    {0xe0, 1, {0x00}},
    {0xe9, 1, {0x01}},
};

static void delay_ms(unsigned milliseconds)
{
    const TickType_t ticks = (milliseconds + portTICK_PERIOD_MS - 1) / portTICK_PERIOD_MS;
    // The first tick may arrive immediately after this call.
    vTaskDelay(ticks + 1);
}

static void reset_panel(unsigned high_before_ms, unsigned high_after_ms)
{
    gpio_set_level(DISPLAY_RESET, 1);
    delay_ms(high_before_ms);
    gpio_set_level(DISPLAY_RESET, 0);
    delay_ms(2);
    gpio_set_level(DISPLAY_RESET, 1);
    delay_ms(high_after_ms);
}

static esp_err_t wait_ready(const char *phase)
{
    delay_ms(1);
    const int64_t start = esp_timer_get_time();
    while (gpio_get_level(DISPLAY_BUSY) == 0) {
        if (esp_timer_get_time() - start >= BUSY_TIMEOUT_US) {
            ESP_LOGE(TAG, "%s: BUSY stayed low for 50 seconds", phase);
            return ESP_ERR_TIMEOUT;
        }
        delay_ms(1);
    }
    ESP_LOGI(TAG, "%s: BUSY released after %lld ms", phase,
             (long long)((esp_timer_get_time() - start) / 1000));
    return ESP_OK;
}

static esp_err_t transfer(spi_device_handle_t spi, int dc, const void *bytes, size_t count)
{
    spi_transaction_t transaction = {
        .length = count * 8,
        .tx_buffer = bytes,
    };
    if (count == 1) {
        transaction.flags = SPI_TRANS_USE_TXDATA;
        transaction.tx_data[0] = *(const uint8_t *)bytes;
    }

    gpio_set_level(DISPLAY_DC, dc);
    gpio_set_level(DISPLAY_CS, 0);
    const esp_err_t result = spi_device_polling_transmit(spi, &transaction);
    gpio_set_level(DISPLAY_CS, 1);
    gpio_set_level(DISPLAY_DC, 1);
    return result;
}

static esp_err_t write_register(spi_device_handle_t spi, register_write_t reg)
{
    esp_err_t result = transfer(spi, 0, &reg.command, 1);
    for (unsigned i = 0; result == ESP_OK && i < reg.count; ++i) {
        result = transfer(spi, 1, &reg.data[i], 1);
    }
    return result;
}

#define TRY(...) do { \
    const esp_err_t error = (__VA_ARGS__); \
    if (error != ESP_OK) { \
        ESP_LOGE(TAG, "%s: %s", #__VA_ARGS__, esp_err_to_name(error)); \
        return error; \
    } \
} while (0)

static esp_err_t fill_white_ram(spi_device_handle_t spi)
{
    uint8_t *white = heap_caps_malloc(HICHI_DISPLAY_FRAME_BYTES, MALLOC_CAP_DMA);
    if (white == NULL) {
        return ESP_ERR_NO_MEM;
    }
    memset(white, 0x55, HICHI_DISPLAY_FRAME_BYTES);
    esp_err_t result = write_register(spi, (register_write_t){0x10, 0, {0}});
    if (result == ESP_OK) {
        result = transfer(spi, 1, white, HICHI_DISPLAY_FRAME_BYTES);
    }
    heap_caps_free(white);
    return result;
}


static esp_err_t set_window(spi_device_handle_t spi, unsigned x, unsigned y,
                            unsigned width, unsigned height)
{
    const unsigned right = x + width - 1;
    const unsigned bottom = y + height - 1;
    const register_write_t window = {0x83, 9, {
        x >> 8, x & 0xff, right >> 8, right & 0xff,
        y >> 8, y & 0xff, bottom >> 8, bottom & 0xff, 1,
    }};
    return write_register(spi, window);
}

static esp_err_t write_init_registers(spi_device_handle_t spi)
{
    for (size_t i = 0; i < sizeof(init_registers) / sizeof(init_registers[0]); ++i) {
        TRY(write_register(spi, init_registers[i]));
    }
    return ESP_OK;
}

static esp_err_t update_window(spi_device_handle_t spi, const uint8_t *pixels,
                               unsigned x, unsigned y, unsigned width, unsigned height,
                               bool partial, const char *phase)
{
    TRY(set_window(spi, x, y, width, height));
    TRY(write_register(spi, (register_write_t){0x10, 0, {0}}));
    TRY(transfer(spi, 1, pixels, (width / 4) * height));
    delay_ms(1);
    TRY(set_window(spi, x, y, width, height));
    TRY(write_register(spi, (register_write_t){0x50, 1, {partial ? 0x97 : 0x37}}));
    TRY(write_register(spi, (register_write_t){0x12, 1, {0x00}}));
    delay_ms(1);
    return wait_ready(phase);
}

static esp_err_t benchmark_regions(spi_device_handle_t spi)
{
    enum { SIDE = 40, LEFT = 240, TOP = 32 };
    static const struct {
        uint8_t fill;
        const char *label;
    } steps[] = {
        {0x00, "region white to black"},
        {0x55, "region black to white"},
        {0x00, "region white to black repeat"},
        {0x55, "region black to white repeat"},
        {0xff, "region white to red"},
        {0xaa, "region red to yellow"},
    };
    uint8_t pixels[(SIDE / 4) * SIDE];
    for (size_t i = 0; i < sizeof(steps) / sizeof(steps[0]); ++i) {
        ESP_LOGI(TAG, "Inspect the display. Next update in 30 seconds: %s", steps[i].label);
        delay_ms(30000);
        memset(pixels, steps[i].fill, sizeof(pixels));
        // Stock re-applies the register sequence after a refresh. The initial
        // write and hibernate flags are clear while the benchmark stays powered.
        TRY(write_init_registers(spi));
        TRY(update_window(spi, pixels, LEFT, TOP, SIDE, SIDE, true, steps[i].label));
    }
    return ESP_OK;
}

static esp_err_t run_panel(spi_device_handle_t spi, const uint8_t *pixels, bool benchmark)
{
    reset_panel(10, 10);
    reset_panel(20, 2);
    TRY(wait_ready("reset"));
    TRY(write_init_registers(spi));
    TRY(write_register(spi, (register_write_t){0x04, 0, {0}}));
    TRY(wait_ready("power on"));

    delay_ms(1);
    TRY(fill_white_ram(spi));
    TRY(update_window(spi, pixels, 0, 0, HICHI_DISPLAY_WIDTH, HICHI_DISPLAY_HEIGHT,
                      false, "full refresh"));
    if (benchmark) {
        TRY(benchmark_regions(spi));
    }

    TRY(write_register(spi, (register_write_t){0x02, 1, {0x00}}));
    TRY(wait_ready("power off"));
    TRY(write_register(spi, (register_write_t){0x07, 1, {0xa5}}));
    delay_ms(100);
    TRY(gpio_set_level(BOARD_ENABLE, 0));
    delay_ms(500);
    ESP_LOGI(TAG, "Panel hibernated");
    return ESP_OK;
}

static esp_err_t setup_board(void)
{
    const gpio_config_t outputs = {
        .pin_bit_mask = (1ULL << BOARD_ENABLE) | (1ULL << DISPLAY_CS) |
                        (1ULL << DISPLAY_DC) | (1ULL << DISPLAY_RESET),
        .mode = GPIO_MODE_OUTPUT,
    };
    const gpio_config_t busy_input = {
        .pin_bit_mask = 1ULL << DISPLAY_BUSY,
        .mode = GPIO_MODE_INPUT,
    };
    TRY(gpio_set_level(DISPLAY_CS, 1));
    TRY(gpio_set_level(DISPLAY_DC, 1));
    TRY(gpio_set_level(DISPLAY_RESET, 1));
    TRY(gpio_config(&outputs));
    TRY(gpio_config(&busy_input));
    TRY(gpio_set_level(BOARD_ENABLE, 1));
    delay_ms(100);
    return ESP_OK;
}

static esp_err_t refresh_display(const uint8_t *pixels, bool benchmark)
{
    const spi_bus_config_t bus = {
        .mosi_io_num = DISPLAY_MOSI,
        .miso_io_num = -1,
        .sclk_io_num = DISPLAY_SCK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .data4_io_num = -1,
        .data5_io_num = -1,
        .data6_io_num = -1,
        .data7_io_num = -1,
        .max_transfer_sz = HICHI_DISPLAY_FRAME_BYTES,
    };
    const spi_device_interface_config_t device = {
        .mode = 0,
        .clock_speed_hz = 4 * 1000 * 1000,
        .spics_io_num = -1,
        .queue_size = 1,
    };
    TRY(spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO));
    spi_device_handle_t spi;
    esp_err_t result = spi_bus_add_device(SPI2_HOST, &device, &spi);
    if (result == ESP_OK) {
        result = setup_board();
        if (result == ESP_OK) {
            result = run_panel(spi, pixels, benchmark);
        }
        const esp_err_t remove_result = spi_bus_remove_device(spi);
        if (result == ESP_OK) {
            result = remove_result;
        }
    }
    const esp_err_t free_result = spi_bus_free(SPI2_HOST);
    return result == ESP_OK ? free_result : result;
}

static esp_err_t update_frame(nvs_handle_t cache, const uint8_t *pixels,
                              bool benchmark, bool *refreshed)
{
    uint8_t digest[DIGEST_BYTES];
    uint8_t previous[DIGEST_BYTES];
    size_t previous_size = sizeof(previous);
    const esp_err_t lookup = nvs_get_blob(cache, FRAME_KEY, previous, &previous_size);
    if (!benchmark) {
        esp_sha(SHA2_256, pixels, HICHI_DISPLAY_FRAME_BYTES, digest);
        if (lookup == ESP_OK && previous_size == sizeof(previous) &&
            memcmp(digest, previous, sizeof(digest)) == 0) {
            return ESP_OK;
        }
    }

    if (lookup != ESP_ERR_NVS_NOT_FOUND) {
        // Persist invalidation before touching the panel. If power is lost,
        // the next boot must refresh even if its desired frame is the old one.
        TRY(nvs_erase_key(cache, FRAME_KEY));
        TRY(nvs_commit(cache));
    }
    if (benchmark) {
        // The final image differs from the baseline. Leave the cache invalid.
        return refresh_display(pixels, true);
    }
    TRY(refresh_display(pixels, false));
    TRY(nvs_set_blob(cache, FRAME_KEY, digest, sizeof(digest)));
    TRY(nvs_commit(cache));
    *refreshed = true;
    return ESP_OK;
}

static esp_err_t apply_frame(const uint8_t *pixels, size_t size, bool benchmark, bool *refreshed)
{
    if (pixels == NULL || size != HICHI_DISPLAY_FRAME_BYTES || refreshed == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    *refreshed = false;
    TRY(nvs_flash_init());
    nvs_handle_t cache;
    TRY(nvs_open("hichi_epd", NVS_READWRITE, &cache));
    const esp_err_t result = update_frame(cache, pixels, benchmark, refreshed);
    nvs_close(cache);
    return result;
}

esp_err_t hichi_display_show(const uint8_t *pixels, size_t size, bool *refreshed)
{
    return apply_frame(pixels, size, false, refreshed);
}

esp_err_t hichi_display_benchmark(const uint8_t *pixels, size_t size)
{
    bool unused;
    return apply_frame(pixels, size, true, &unused);
}
