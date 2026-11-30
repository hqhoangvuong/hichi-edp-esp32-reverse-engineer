#include <string.h>

#include "esp_attr.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "hichi_display.h"

enum {
    LAST_VALUE = 100,
    GLYPH_WIDTH = 5,
    GLYPH_HEIGHT = 7,
    SCALE = 20,
    GAP = SCALE,
    HOLD_MS = 30000,
};

static const char *const TAG = "counter";
static DMA_ATTR uint8_t frame[HICHI_DISPLAY_FRAME_BYTES];

static const uint8_t digits[10][GLYPH_HEIGHT] = {
    {14, 17, 19, 21, 25, 17, 14},
    { 4, 12,  4,  4,  4,  4, 14},
    {14, 17,  1,  2,  4,  8, 31},
    {30,  1,  1, 14,  1,  1, 30},
    { 2,  6, 10, 18, 31,  2,  2},
    {31, 16, 16, 30,  1,  1, 30},
    {14, 16, 16, 30, 17, 17, 14},
    {31,  1,  2,  4,  8,  8,  8},
    {14, 17, 17, 14, 17, 17, 14},
    {14, 17, 17, 15,  1,  1, 14},
};

static void draw_digit(unsigned digit, unsigned x, unsigned y)
{
    for (unsigned row = 0; row < GLYPH_HEIGHT; ++row) {
        for (unsigned col = 0; col < GLYPH_WIDTH; ++col) {
            if ((digits[digit][row] & (1U << (GLYPH_WIDTH - 1 - col))) == 0) {
                continue;
            }
            const unsigned byte_x = (x + col * SCALE) / 4;
            for (unsigned line = 0; line < SCALE; ++line) {
                const unsigned pixel_y = y + row * SCALE + line;
                memset(frame + pixel_y * HICHI_DISPLAY_ROW_BYTES + byte_x,
                       0x00, SCALE / 4);
            }
        }
    }
}

static void draw_number(unsigned value)
{
    const unsigned count = value >= 100 ? 3 : value >= 10 ? 2 : 1;
    const unsigned width = count * GLYPH_WIDTH * SCALE + (count - 1) * GAP;
    const unsigned y = (HICHI_DISPLAY_HEIGHT - GLYPH_HEIGHT * SCALE) / 2;
    unsigned x = ((HICHI_DISPLAY_WIDTH - width) / 2) & ~3U;
    unsigned divisor = count == 3 ? 100 : count == 2 ? 10 : 1;

    // Black blocks are byte-aligned so each byte covers four whole pixels.
    memset(frame, 0x55, sizeof(frame));
    for (; divisor > 0; divisor /= 10) {
        draw_digit(value / divisor % 10, x, y);
        x += GLYPH_WIDTH * SCALE + GAP;
    }
}

void app_main(void)
{
    for (unsigned value = 0; value <= LAST_VALUE; ++value) {
        draw_number(value);
        bool refreshed;
        const esp_err_t result = hichi_display_show(frame, sizeof(frame), &refreshed);
        if (result != ESP_OK) {
            ESP_LOGE(TAG, "Stopped at %u: %s", value, esp_err_to_name(result));
            return;
        }
        ESP_LOGI(TAG, "Showing %u", value);
        if (value < LAST_VALUE) {
            vTaskDelay(pdMS_TO_TICKS(HOLD_MS));
        }
    }
}
