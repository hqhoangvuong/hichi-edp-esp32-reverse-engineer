// Host implementation of the ESP-IDF calls used by hichi_display, recording a
// pin-level trace in the same format as mock_bus.h:
//   - GPIO3 / GPIO7 writes        -> "gpio <pin> <level>" (once configured as output)
//   - vTaskDelay(ticks)           -> "delay <ticks - 1>"  (driver adds one tick)
//   - CS low..high with DC low    -> "command 0x<hh>"
//   - CS low..high, DC high, 1 B  -> "data <hh>" (merged with preceding data)
//   - CS low..high, DC high, more -> "stream <n> fill=<hh>|frame|other"
//   - BUSY sampling               -> "wait_busy" (pre-sample delay folded in)
// It also asserts SPI configuration and pin hygiene (CS framing, DC stable
// while CS is low).

#include "fake_idf.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "sha/sha_core.h"
#include <time.h>

fake_idf_t fake;

static char trace_buf[1 << 16];
static size_t trace_len;
static int levels[32];
static int configured_output[32];
static uint8_t frame_bytes[40000];
static size_t frame_count;
static unsigned frame_transactions;
static int frame_dc;
static int cs_low;
static int bus_initialized, device_added;

static void fail(const char *what)
{
    fprintf(stderr, "fake_idf violation: %s\n", what);
    ++fake.violations;
}

static void append(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    trace_len += (size_t)vsnprintf(trace_buf + trace_len, sizeof(trace_buf) - trace_len, format, args);
    va_end(args);
    if (trace_len + 1 < sizeof(trace_buf)) {
        trace_buf[trace_len++] = '\n';
        trace_buf[trace_len] = '\0';
    }
}

static char *last_line(void)
{
    if (trace_len == 0) {
        return NULL;
    }
    size_t i = trace_len - 1;
    while (i > 0 && trace_buf[i - 1] != '\n') {
        --i;
    }
    return trace_buf + i;
}

void fake_idf_reset(void)
{
    fake_idf_t next = {
        .busy_polls = fake.busy_polls,
        .expected_frame = fake.expected_frame,
        .now_s = fake.now_s,
    };
    memcpy(next.nvs, fake.nvs, sizeof(next.nvs));
    fake = next;
    trace_len = 0;
    trace_buf[0] = '\0';
}

const char *fake_idf_trace(void)
{
    return trace_buf;
}

const char *esp_err_to_name(esp_err_t code)
{
    return code == ESP_OK ? "ESP_OK" : "error";
}

// ---- GPIO ----
esp_err_t gpio_config(const gpio_config_t *cfg)
{
    // ESP-IDF 6.1 reserves output pins in gpio_config() and warns "conflict
    // found for GPIO[n]" when one is configured again; only gpio_reset_pin()
    // releases it (esp_driver_gpio/src/gpio.c). The mask lives in RAM, like
    // the driver's own state, so it lasts for the whole host process.
    static uint64_t reserved;
    if (cfg->mode == GPIO_MODE_OUTPUT) {
        if (reserved & cfg->pin_bit_mask) {
            fail("gpio_config on an already reserved output pin");
        }
        reserved |= cfg->pin_bit_mask;
    }
    for (int pin = 0; pin < 32; ++pin) {
        if (cfg->pin_bit_mask & (1ULL << pin)) {
            configured_output[pin] = cfg->mode == GPIO_MODE_OUTPUT;
        }
    }
    return ESP_OK;
}

static void end_wait(void)
{
    fake.in_wait = 0;
}

static void finish_frame(void)
{
    if (frame_dc == 0) {
        if (frame_count != 1) {
            fail("command frame is not exactly one byte");
        }
        append("command 0x%02x", frame_bytes[0]);
        return;
    }
    if (frame_count == 1 && frame_transactions == 1) {
        char *line = last_line();
        if (line != NULL && strncmp(line, "data ", 5) == 0) {
            trace_len -= 1;
            trace_buf[trace_len] = '\0';
            char tail[8];
            snprintf(tail, sizeof(tail), " %02x", frame_bytes[0]);
            append("%s", tail);
        } else {
            append("data %02x", frame_bytes[0]);
        }
        return;
    }
    int uniform = 1;
    for (size_t i = 1; i < frame_count; ++i) {
        uniform &= frame_bytes[i] == frame_bytes[0];
    }
    if (fake.expected_frame != NULL && frame_count == 30000 &&
        memcmp(frame_bytes, fake.expected_frame, 30000) == 0) {
        append("stream %zu frame", frame_count);
    } else if (uniform) {
        append("stream %zu fill=%02x", frame_count, frame_bytes[0]);
    } else {
        append("stream %zu other", frame_count);
    }
}

esp_err_t gpio_set_level(gpio_num_t pin, uint32_t level)
{
    const int lvl = level != 0;
    if (pin == GPIO_NUM_10 && !configured_output[pin]) {
        // Preloading the idle level before gpio_config is not a CS edge.
    } else if (pin == GPIO_NUM_10) {
        if (lvl == 0 && levels[pin] == 1) {
            end_wait();
            cs_low = 1;
            frame_count = 0;
            frame_transactions = 0;
            frame_dc = levels[GPIO_NUM_6];
        } else if (lvl == 1 && levels[pin] == 0) {
            cs_low = 0;
            if (frame_transactions == 0) {
                fail("CS pulse without SPI transfer");
            } else {
                finish_frame();
            }
        }
    } else if (pin == GPIO_NUM_6) {
        if (cs_low && lvl != levels[pin]) {
            fail("DC changed while CS low");
        }
    } else if ((pin == GPIO_NUM_3 || pin == GPIO_NUM_7) && configured_output[pin]) {
        // Writes before gpio_config only preload the idle level; not logged.
        end_wait();
        append("gpio %d %d", (int)pin, lvl);
    }
    levels[pin] = lvl;
    return ESP_OK;
}

int gpio_get_level(gpio_num_t pin)
{
    if (pin != GPIO_NUM_8) {
        fail("unexpected gpio_get_level");
        return 0;
    }
    if (!fake.in_wait) {
        char *line = last_line();
        if (line == NULL || strcmp(line, "delay 1\n") != 0) {
            fail("BUSY sampled without 1 ms pre-delay");
        } else {
            trace_len = (size_t)(line - trace_buf);
            trace_buf[trace_len] = '\0';
        }
        append("wait_busy");
        fake.in_wait = 1;
        fake.polls_left = fake.busy_polls;
    }
    if (fake.polls_left > 0) {
        --fake.polls_left;
        return 0;
    }
    end_wait();
    return 1;
}

// ---- SPI ----
esp_err_t spi_bus_initialize(spi_host_device_t host, const spi_bus_config_t *cfg, spi_dma_chan_t dma)
{
    if (host != SPI2_HOST || cfg->sclk_io_num != 4 || cfg->mosi_io_num != 5 || cfg->miso_io_num != -1 ||
        dma != SPI_DMA_CH_AUTO || bus_initialized) {
        fail("SPI bus configuration");
    }
    fake.max_transfer = cfg->max_transfer_sz;
    bus_initialized = 1;
    return ESP_OK;
}

esp_err_t spi_bus_free(spi_host_device_t host)
{
    (void)host;
    if (!bus_initialized || device_added) {
        fail("spi_bus_free order");
    }
    bus_initialized = 0;
    ++fake.bus_frees;
    return ESP_OK;
}

esp_err_t spi_bus_add_device(spi_host_device_t host, const spi_device_interface_config_t *cfg,
                             spi_device_handle_t *handle)
{
    (void)host;
    if (cfg->mode != 0 || cfg->clock_speed_hz != 4000000 || cfg->spics_io_num != -1) {
        fail("SPI device configuration (expect mode 0, 4 MHz, software CS)");
    }
    device_added = 1;
    *handle = (spi_device_handle_t)&device_added;
    return ESP_OK;
}

esp_err_t spi_bus_remove_device(spi_device_handle_t handle)
{
    (void)handle;
    device_added = 0;
    return ESP_OK;
}

esp_err_t spi_device_polling_transmit(spi_device_handle_t handle, spi_transaction_t *t)
{
    (void)handle;
    if (!cs_low) {
        fail("SPI transfer with CS high");
    }
    const size_t n = t->length / 8;
    if (n * 8 != t->length || (int)n > fake.max_transfer) {
        fail("SPI transfer length");
    }
    const uint8_t *src = (t->flags & SPI_TRANS_USE_TXDATA) ? t->tx_data : t->tx_buffer;
    if ((t->flags & SPI_TRANS_USE_TXDATA) && n > 4) {
        fail("TXDATA longer than 4 bytes");
    }
    if (frame_count + n > sizeof(frame_bytes)) {
        fail("frame overflow");
        return ESP_FAIL;
    }
    memcpy(frame_bytes + frame_count, src, n);
    frame_count += n;
    ++frame_transactions;
    return ESP_OK;
}

// ---- time ----
void vTaskDelay(const TickType_t ticks)
{
    fake.clock_us += (int64_t)ticks * 1000;
    if (!fake.in_wait) {
        append("delay %u", (unsigned)(ticks - 1));
    }
}

int64_t esp_timer_get_time(void)
{
    return fake.clock_us;
}

// ---- memory / sha ----
void *heap_caps_malloc(size_t size, uint32_t caps)
{
    (void)caps;
    return malloc(size);
}

void heap_caps_free(void *ptr)
{
    free(ptr);
}

void esp_sha(esp_sha_type type, const unsigned char *input, size_t ilen, unsigned char *output)
{
    (void)type;
    // Not SHA-256; any stable digest suffices for the cache flow.
    uint64_t h = 1469598103934665603ULL;
    memset(output, 0, 32);
    for (size_t i = 0; i < ilen; ++i) {
        h = (h ^ input[i]) * 1099511628211ULL;
        output[i % 32] ^= (uint8_t)(h >> 24);
    }
}

// ---- RTC memory ----
// The linker provides these bounds for the section RTC_DATA_ATTR uses in
// idf_stub/esp_attr.h.
extern uint8_t __start_fake_rtc_data[] __attribute__((weak));
extern uint8_t __stop_fake_rtc_data[] __attribute__((weak));

void fake_idf_power_cycle(void)
{
    if (__start_fake_rtc_data != NULL) {
        memset(__start_fake_rtc_data, 0, (size_t)(__stop_fake_rtc_data - __start_fake_rtc_data));
    }
}

// ---- clock ----
// Replaces libc time() so tests control the cache clock.
time_t time(time_t *out)
{
    if (out != NULL) {
        *out = (time_t)fake.now_s;
    }
    return (time_t)fake.now_s;
}

// ---- NVS (small key/value store) ----
static fake_nvs_entry_t *find(const char *key)
{
    for (size_t i = 0; i < FAKE_NVS_ENTRIES; ++i) {
        if (fake.nvs[i].used && strcmp(fake.nvs[i].key, key) == 0) {
            return &fake.nvs[i];
        }
    }
    return NULL;
}

esp_err_t nvs_flash_init(void) { return ESP_OK; }
esp_err_t nvs_open(const char *ns, nvs_open_mode_t mode, nvs_handle_t *out)
{
    if (strcmp(ns, "hichi_epd") != 0 || mode != NVS_READWRITE) {
        fail("nvs_open namespace");
    }
    *out = 1;
    return ESP_OK;
}
esp_err_t nvs_get_blob(nvs_handle_t h, const char *key, void *out, size_t *len)
{
    (void)h;
    const fake_nvs_entry_t *e = find(key);
    if (e == NULL) {
        return ESP_ERR_NVS_NOT_FOUND;
    }
    if (out == NULL) {
        *len = e->len;
        return ESP_OK;
    }
    if (*len < e->len) {
        return ESP_ERR_NVS_INVALID_LENGTH;
    }
    memcpy(out, e->data, e->len);
    *len = e->len;
    return ESP_OK;
}
esp_err_t nvs_set_blob(nvs_handle_t h, const char *key, const void *value, size_t len)
{
    (void)h;
    fake_nvs_entry_t *e = find(key);
    for (size_t i = 0; e == NULL && i < FAKE_NVS_ENTRIES; ++i) {
        if (!fake.nvs[i].used) {
            e = &fake.nvs[i];
        }
    }
    if (e == NULL || len > sizeof(e->data) || strlen(key) >= sizeof(e->key)) {
        fail("fake NVS full");
        return ESP_FAIL;
    }
    e->used = 1;
    strcpy(e->key, key);
    memcpy(e->data, value, len);
    e->len = len;
    ++fake.nvs_writes;
    return ESP_OK;
}
esp_err_t nvs_erase_key(nvs_handle_t h, const char *key)
{
    (void)h;
    fake_nvs_entry_t *e = find(key);
    if (e == NULL) {
        return ESP_ERR_NVS_NOT_FOUND;
    }
    e->used = 0;
    return ESP_OK;
}
esp_err_t nvs_commit(nvs_handle_t h) { (void)h; return ESP_OK; }
void nvs_close(nvs_handle_t h) { (void)h; }

int fake_nvs_has(const char *key)
{
    return find(key) != NULL;
}
