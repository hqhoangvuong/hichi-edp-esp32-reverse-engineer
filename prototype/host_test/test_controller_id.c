// Runs prototype/controller_id against a pin-level model of the panel
// controller that answers 0x70 / 0x51 / 0x40 in mode 0, MSB first. The model
// supports one read framing at a time, so each run proves the program decodes
// that framing and reports the other as "no answer".
// Usage: test_controller_id

#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "check.h"
#include "driver/gpio.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

int check_failures;
void app_main(void);

#define CS 10
#define DC 6
#define SCK 4
#define SDA 5
#define RESET 7
#define BUSY 8
#define ENABLE 3
enum { FRAMING_SEPARATE, FRAMING_SINGLE };

static struct {
    int framing;
    int level[32];
    bool sda_input;
    bool resets_seen;
    // command decode
    uint8_t shift;
    int bits;
    uint8_t last_command;
    // read-out
    const uint8_t *out;
    size_t out_len, out_byte;
    int out_bit;  // 7..0, -1 = not outputting
    bool deep_sleep;
    unsigned sda_conflicts;
    char log[4096];
} m;

static const uint8_t REV[3] = {0x06, 0x05, 0x01};
static const uint8_t LPD[1] = {0x01};
static const uint8_t TSC[2] = {0x17, 0x00};  // 23 C

static void start_output(void)
{
    const uint8_t *src = NULL;
    size_t len = 0;
    switch (m.last_command) {
    case 0x70: src = REV; len = sizeof(REV); break;
    case 0x51: src = LPD; len = sizeof(LPD); break;
    case 0x40: src = TSC; len = sizeof(TSC); break;
    default: break;
    }
    m.out = src;
    m.out_len = len;
    m.out_byte = 0;
    m.out_bit = src != NULL ? 7 : -1;
}

esp_err_t gpio_set_level(gpio_num_t gpio, uint32_t level)
{
    const int pin = (int)gpio;
    const int old = m.level[pin];
    const int now = level != 0;
    m.level[pin] = now;
    if (pin == CS && old == 1 && now == 0) {
        m.bits = 0;
        m.out_bit = -1;
        if (m.level[DC] == 1 && m.framing == FRAMING_SEPARATE) {
            start_output();  // MSB after the CSB falling edge when DC is high
        }
    } else if (pin == CS && now == 1) {
        m.out_bit = -1;
    } else if (pin == DC && old == 0 && now == 1 && m.level[CS] == 0 && m.bits == 8 &&
               m.framing == FRAMING_SINGLE) {
        start_output();  // same-frame read after the command byte
    } else if (pin == SCK && m.level[CS] == 0) {
        if (old == 0 && now == 1 && m.level[DC] == 0 && !m.sda_input) {
            m.shift = (uint8_t)((m.shift << 1) | (m.level[SDA] & 1));
            if (++m.bits == 8) {
                m.last_command = m.shift;
            }
        } else if (old == 0 && now == 1 && m.level[DC] == 1 && !m.sda_input && m.last_command == 0x07) {
            m.shift = (uint8_t)((m.shift << 1) | (m.level[SDA] & 1));
            if (++m.bits == 8 && m.shift == 0xa5) {
                m.deep_sleep = true;
            }
        } else if (old == 1 && now == 0 && m.out_bit >= 0) {
            if (--m.out_bit < 0 && ++m.out_byte < m.out_len) {
                m.out_bit = 7;
            }
        }
    } else if (pin == RESET && now == 0) {
        m.resets_seen = true;
    }
    if (pin == SDA && m.out_bit >= 0 && !m.sda_input) {
        ++m.sda_conflicts;  // host driving while the controller drives
    }
    return ESP_OK;
}

int gpio_get_level(gpio_num_t gpio)
{
    const int pin = (int)gpio;
    if (pin == BUSY) {
        return 1;
    }
    if (pin == SDA && m.sda_input) {
        if (m.out_bit >= 0 && m.out_byte < m.out_len) {
            return (m.out[m.out_byte] >> m.out_bit) & 1;
        }
        return 1;  // undriven line reads high in this model
    }
    return m.level[pin];
}

esp_err_t gpio_set_direction(gpio_num_t gpio, gpio_mode_t mode)
{
    const int pin = (int)gpio;
    if (pin == SDA) {
        m.sda_input = mode == GPIO_MODE_INPUT;
    }
    return ESP_OK;
}

esp_err_t gpio_config(const gpio_config_t *cfg)
{
    if (cfg->pin_bit_mask & (1ULL << SDA)) {
        m.sda_input = cfg->mode == GPIO_MODE_INPUT;
    }
    return ESP_OK;
}

void vTaskDelay(const TickType_t ticks) { (void)ticks; }
void esp_rom_delay_us(uint32_t us) { (void)us; }

// esp_log.h stub prints to stderr; capture through a wrapper instead.
int capture(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    const size_t used = strlen(m.log);
    vsnprintf(m.log + used, sizeof(m.log) - used, format, args);
    va_end(args);
    return 0;
}

static void run(int framing)
{
    memset(&m, 0, sizeof(m));
    m.framing = framing;
    m.level[CS] = 1;
    app_main();
    CHECK(m.resets_seen);
    CHECK(m.deep_sleep);
    CHECK_EQ_INT(m.sda_conflicts, 0);
    CHECK_EQ_INT(m.level[ENABLE], 0);
}

int main(void)
{
    run(FRAMING_SEPARATE);
    CHECK(strstr(m.log, "REV 0x70 (separate)      06 05 01") != NULL);
    CHECK(strstr(m.log, "separate framing: matches the HX8717-A") != NULL);
    CHECK(strstr(m.log, "single framing:   no answer") != NULL);
    CHECK(strstr(m.log, "on-chip temperature about 23 C") != NULL);
    CHECK(strstr(m.log, "LPD 0x51 (separate)      01") != NULL);

    run(FRAMING_SINGLE);
    CHECK(strstr(m.log, "REV 0x70 (single)        06 05 01") != NULL);
    CHECK(strstr(m.log, "single framing:   matches the HX8717-A") != NULL);
    CHECK(strstr(m.log, "separate framing: no answer") != NULL);

    if (check_failures != 0) {
        fprintf(stderr, "%s\ntest_controller_id: %d check(s) failed\n", m.log, check_failures);
        return 1;
    }
    printf("test_controller_id: all checks passed\n");
    return 0;
}
