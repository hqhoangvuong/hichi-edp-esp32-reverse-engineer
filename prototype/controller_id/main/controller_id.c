// Read-only controller identification for the Hichi e-paper panel.
//
// Resets the panel exactly like the stock firmware, then reads three registers
// without writing any configuration, powering the panel on or refreshing:
//   0x70 REV  (3 bytes)  HX8717-A documents 06 05 01, JD79668AA 06 02 01
//   0x51 LPD  (1 byte)   bit 0: 1 = supply normal, 0 = low (< 2.5 V)
//   0x40 TSC  (2 bytes)  on-chip temperature, first byte signed degrees C
// Then sends deep sleep (0x07 0xA5, as stock) and drives GPIO3 low.
// See reverse-engineering/PANEL-RESEARCH.md for the sources.
//
// The board has no MISO line. In 4-wire mode the controller answers on SDA,
// which is GPIO5 (MOSI). This program therefore bit-bangs SPI mode 0 at about
// 100 kHz and turns GPIO5 into an input only while CS is low with DC high
// during a read. The SPI peripheral is not used.
//
// Two read framings are tried, because the datasheets show both:
//   separate: command in one CS frame, data in a second CS frame with DC high
//             ("MSB output after the CSB falling edge if DC is high", HX8717)
//   single:   command, then DC high and data in the same CS frame
// Requires owner approval before flashing (AGENTS.md); flash the app only.

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define PIN_BOARD_ENABLE GPIO_NUM_3
#define PIN_SCK GPIO_NUM_4
#define PIN_SDA GPIO_NUM_5
#define PIN_DC GPIO_NUM_6
#define PIN_RESET GPIO_NUM_7
#define PIN_BUSY GPIO_NUM_8
#define PIN_CS GPIO_NUM_10

enum {
    HALF_PERIOD_US = 5,
    BUSY_TIMEOUT_MS = 2000,
};

static const char *const TAG = "controller_id";

static void delay_ms(uint32_t ms)
{
    vTaskDelay(pdMS_TO_TICKS(ms) + 1);
}

static void sda_output(void)
{
    gpio_set_level(PIN_SDA, 0);
    gpio_set_direction(PIN_SDA, GPIO_MODE_OUTPUT);
}

static void sda_input(void)
{
    gpio_set_direction(PIN_SDA, GPIO_MODE_INPUT);
}

static void write_bits(uint8_t value)
{
    for (int bit = 7; bit >= 0; --bit) {
        gpio_set_level(PIN_SDA, (value >> bit) & 1);
        esp_rom_delay_us(HALF_PERIOD_US);
        gpio_set_level(PIN_SCK, 1);  // controller samples on the rising edge
        esp_rom_delay_us(HALF_PERIOD_US);
        gpio_set_level(PIN_SCK, 0);
    }
}

static uint8_t read_bits(void)
{
    uint8_t value = 0;
    for (int bit = 7; bit >= 0; --bit) {
        esp_rom_delay_us(HALF_PERIOD_US);
        gpio_set_level(PIN_SCK, 1);
        esp_rom_delay_us(HALF_PERIOD_US);
        value = (uint8_t)((value << 1) | (gpio_get_level(PIN_SDA) & 1));
        gpio_set_level(PIN_SCK, 0);  // controller shifts the next bit out
    }
    return value;
}

static void write_command(uint8_t command)
{
    gpio_set_level(PIN_DC, 0);
    gpio_set_level(PIN_CS, 0);
    write_bits(command);
    gpio_set_level(PIN_CS, 1);
    gpio_set_level(PIN_DC, 1);
}

static void write_data(uint8_t value)
{
    gpio_set_level(PIN_DC, 1);
    gpio_set_level(PIN_CS, 0);
    write_bits(value);
    gpio_set_level(PIN_CS, 1);
}

// Data phase: DC high, SDA released, CS low, n bytes, CS high, SDA driven again.
static void read_frame(uint8_t *out, size_t count)
{
    gpio_set_level(PIN_DC, 1);
    sda_input();
    gpio_set_level(PIN_CS, 0);
    for (size_t i = 0; i < count; ++i) {
        out[i] = read_bits();
    }
    gpio_set_level(PIN_CS, 1);
    sda_output();
}

static void read_separate(uint8_t command, uint8_t *out, size_t count)
{
    write_command(command);
    esp_rom_delay_us(20);
    read_frame(out, count);
}

static void read_single(uint8_t command, uint8_t *out, size_t count)
{
    gpio_set_level(PIN_DC, 0);
    gpio_set_level(PIN_CS, 0);
    write_bits(command);
    gpio_set_level(PIN_DC, 1);
    sda_input();
    for (size_t i = 0; i < count; ++i) {
        out[i] = read_bits();
    }
    gpio_set_level(PIN_CS, 1);
    sda_output();
}

static bool wait_ready(const char *phase)
{
    delay_ms(1);
    for (uint32_t waited = 0; gpio_get_level(PIN_BUSY) == 0; ++waited) {
        if (waited >= BUSY_TIMEOUT_MS) {
            ESP_LOGE(TAG, "%s: BUSY stayed low for %d ms", phase, BUSY_TIMEOUT_MS);
            return false;
        }
        delay_ms(1);
    }
    return true;
}

static void reset_pulse(uint32_t high_before_ms, uint32_t high_after_ms)
{
    gpio_set_level(PIN_RESET, 1);
    delay_ms(high_before_ms);
    gpio_set_level(PIN_RESET, 0);
    delay_ms(2);
    gpio_set_level(PIN_RESET, 1);
    delay_ms(high_after_ms);
}

static void setup_pins(void)
{
    gpio_set_level(PIN_CS, 1);
    gpio_set_level(PIN_DC, 1);
    gpio_set_level(PIN_RESET, 1);
    gpio_set_level(PIN_SCK, 0);
    gpio_set_level(PIN_SDA, 0);
    const gpio_config_t outputs = {
        .pin_bit_mask = (1ULL << PIN_BOARD_ENABLE) | (1ULL << PIN_SCK) | (1ULL << PIN_SDA) |
                        (1ULL << PIN_DC) | (1ULL << PIN_RESET) | (1ULL << PIN_CS),
        .mode = GPIO_MODE_OUTPUT,
    };
    const gpio_config_t busy = {
        .pin_bit_mask = 1ULL << PIN_BUSY,
        .mode = GPIO_MODE_INPUT,
    };
    gpio_config(&outputs);
    gpio_config(&busy);
}

static void hex(const char *label, const uint8_t *bytes, size_t count)
{
    char text[3 * 8 + 1] = "";
    for (size_t i = 0; i < count && i < 8; ++i) {
        snprintf(text + 3 * i, sizeof(text) - 3 * i, "%02x ", bytes[i]);
    }
    ESP_LOGI(TAG, "%-24s %s", label, text);
}

static bool uniform(const uint8_t *bytes, size_t count, uint8_t value)
{
    for (size_t i = 0; i < count; ++i) {
        if (bytes[i] != value) {
            return false;
        }
    }
    return true;
}

static const char *identify(const uint8_t rev[3])
{
    static const uint8_t hx8717[3] = {0x06, 0x05, 0x01};
    static const uint8_t jd79668[3] = {0x06, 0x02, 0x01};
    if (memcmp(rev, hx8717, 3) == 0) {
        return "matches the HX8717-A datasheet default (06 05 01)";
    }
    if (memcmp(rev, jd79668, 3) == 0) {
        return "matches the JD79668AA datasheet default (06 02 01)";
    }
    if (uniform(rev, 3, 0x00) || uniform(rev, 3, 0xff)) {
        return "no answer (all 00 or FF): this framing does not read back";
    }
    return "unknown value (possibly a customized revision field)";
}

void app_main(void)
{
    // Wait for native USB to reconnect so the log is visible.
    vTaskDelay(pdMS_TO_TICKS(3000));
    ESP_LOGI(TAG, "Read-only controller identification. No init, power-on or refresh.");
    setup_pins();
    gpio_set_level(PIN_BOARD_ENABLE, 1);
    delay_ms(100);
    reset_pulse(10, 10);
    reset_pulse(20, 2);
    if (!wait_ready("reset")) {
        ESP_LOGE(TAG, "Stopped without sending commands. Check the panel connection.");
        return;
    }

    uint8_t rev_a[3], rev_b[3], lpd_a[1], lpd_b[1];
    read_separate(0x70, rev_a, sizeof(rev_a));
    read_single(0x70, rev_b, sizeof(rev_b));
    read_separate(0x51, lpd_a, sizeof(lpd_a));
    read_single(0x51, lpd_b, sizeof(lpd_b));

    // TSC may start a measurement (JD79668 marks it as a BUSY flag command):
    // wait for BUSY before reading the result.
    uint8_t tsc[2];
    write_command(0x40);
    const bool tsc_ready = wait_ready("temperature");
    if (tsc_ready) {
        read_frame(tsc, sizeof(tsc));
    }

    hex("REV 0x70 (separate)", rev_a, sizeof(rev_a));
    hex("REV 0x70 (single)", rev_b, sizeof(rev_b));
    ESP_LOGI(TAG, "  separate framing: %s", identify(rev_a));
    ESP_LOGI(TAG, "  single framing:   %s", identify(rev_b));
    hex("LPD 0x51 (separate)", lpd_a, sizeof(lpd_a));
    hex("LPD 0x51 (single)", lpd_b, sizeof(lpd_b));
    ESP_LOGI(TAG, "  bit 0: 1 = supply normal, 0 = low supply");
    if (tsc_ready) {
        hex("TSC 0x40", tsc, sizeof(tsc));
        ESP_LOGI(TAG, "  on-chip temperature about %d C (first byte, signed)", (int8_t)tsc[0]);
    }

    // Same tail as the stock sleep path: deep sleep, 100 ms, GPIO3 low.
    write_command(0x07);
    write_data(0xa5);
    delay_ms(100);
    gpio_set_level(PIN_BOARD_ENABLE, 0);
    delay_ms(500);
    ESP_LOGI(TAG, "Panel in deep sleep. Done.");
}
