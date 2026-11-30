#include "hichi_epd.h"

#include <string.h>

typedef struct {
    uint8_t command;
    uint8_t count;
    uint8_t data[6];
} register_write_t;

// Register initialization recovered from 0x420158e8. Byte-for-byte identical
// to Good Display's GDEY042F51 reference code and to GxEPD2 1.6.5
// GxEPD2_420c_GDEY0420F51 (15 commands, 32 data bytes). Meanings per the
// HX8717-A / JD79668AA datasheets; see reverse-engineering/PANEL-RESEARCH.md.
// Do not change these values: the waveform lives in panel OTP and these
// voltages and VCOM belong to it. The one documented exception is the PLL
// byte, sent from panel->pll (HICHI_EPD_PLL_DEFAULT, 75 Hz).
static const register_write_t init_registers[] = {
    {0x00, 2, {0x0f, 0x09}},                          // PSR: 400x300, OTP LUT, defaults
    {0x01, 6, {0x07, 0x00, 0x22, 0x78, 0x0a, 0x22}},  // PWR: +-20 V gate, 15/6.4/-4 V source
    {0x03, 3, {0x10, 0x54, 0x44}},                    // POFS: power-off rail timing
    {0x06, 3, {0x26, 0x26, 0x26}},                    // BTST: booster soft start
    {0x30, 1, {HICHI_EPD_PLL_STOCK}},                 // PLL: stock 50 Hz; panel->pll is sent
    {0x41, 1, {0x00}},                                // TSE: internal sensor, +0 C
    {0x50, 1, {0x37}},                                // CDI: border white, 10 Hsync
    {0x60, 2, {0x02, 0x02}},                          // undocumented (likely TCON)
    {0x61, 4, {0x01, 0x90, 0x01, 0x2c}},              // TRES: 400 x 300
    {0x65, 4, {0x00, 0x00, 0x00, 0x00}},              // GSST (JD79668): start 0/0
    {0x82, 1, {0xad}},                                // VDCS: VCOM -2.25 V
    {0xe7, 1, {0x1c}},                                // undocumented
    {0xe3, 1, {0x22}},                                // PWS: power saving widths
    {0xe0, 1, {0x00}},                                // CCSET (JD79668): no cascade
    {0xe9, 1, {0x01}},                                // undocumented
};

enum {
    CMD_POWER_OFF = 0x02,
    CMD_POWER_ON = 0x04,
    CMD_DEEP_SLEEP = 0x07,
    CMD_DATA_START = 0x10,
    CMD_PLL = 0x30,
    CMD_DISPLAY_REFRESH = 0x12,
    CMD_VCOM_DATA_INTERVAL = 0x50,
    CMD_RAM_WINDOW = 0x83,
    VCOM_FULL = 0x37,
    VCOM_PARTIAL = 0x97,
    DEEP_SLEEP_CHECK = 0xa5,
    WHITE_FILL = 0x55,
};

#define TRY(expression) do { \
    const int error_ = (expression); \
    if (error_ != HICHI_EPD_OK) { \
        return error_; \
    } \
} while (0)

static int io(int result)
{
    return result == 0 ? HICHI_EPD_OK : HICHI_EPD_ERR_IO;
}

static void delay(hichi_epd_t *panel, uint32_t milliseconds)
{
    panel->bus->delay_ms(panel->bus->ctx, milliseconds);
}

static int command(hichi_epd_t *panel, uint8_t value)
{
    return io(panel->bus->command(panel->bus->ctx, value));
}

static int write_register(hichi_epd_t *panel, uint8_t reg, const uint8_t *data, size_t count)
{
    TRY(command(panel, reg));
    for (size_t i = 0; i < count; ++i) {
        TRY(io(panel->bus->data(panel->bus->ctx, data[i])));
    }
    return HICHI_EPD_OK;
}

static int write_register1(hichi_epd_t *panel, uint8_t reg, uint8_t value)
{
    return write_register(panel, reg, &value, 1);
}

static int wait_ready(hichi_epd_t *panel, const char *phase)
{
    const hichi_epd_bus_t *bus = panel->bus;
    // Stock waits 1 ms before the first sample.
    delay(panel, 1);
    const int64_t start = bus->now_us(bus->ctx);
    const int64_t timeout_us = (int64_t)panel->busy_timeout_ms * 1000;
    for (;;) {
        const bool busy = bus->busy_level(bus->ctx) == HICHI_EPD_BUSY_ACTIVE_LEVEL;
        const int64_t elapsed = bus->now_us(bus->ctx) - start;
        if (!busy || elapsed >= timeout_us) {
            if (bus->busy_report != NULL) {
                bus->busy_report(bus->ctx, phase, (uint32_t)(elapsed / 1000), busy);
            }
            // Stock returns normally on timeout. This driver reports it so the
            // caller can stop instead of sending more commands to a stuck panel.
            return busy ? HICHI_EPD_ERR_TIMEOUT : HICHI_EPD_OK;
        }
        delay(panel, 1);
    }
}

static void reset_pulse(hichi_epd_t *panel, uint32_t high_before_ms, uint32_t high_after_ms)
{
    const hichi_epd_bus_t *bus = panel->bus;
    bus->set_reset(bus->ctx, 1);
    delay(panel, high_before_ms);
    bus->set_reset(bus->ctx, 0);
    delay(panel, 2);
    bus->set_reset(bus->ctx, 1);
    delay(panel, high_after_ms);
}

static int set_window(hichi_epd_t *panel, unsigned x, unsigned y, unsigned width, unsigned height)
{
    const unsigned right = x + width - 1;
    const unsigned bottom = y + height - 1;
    const uint8_t window[9] = {
        (uint8_t)(x >> 8), (uint8_t)x, (uint8_t)(right >> 8), (uint8_t)right,
        (uint8_t)(y >> 8), (uint8_t)y, (uint8_t)(bottom >> 8), (uint8_t)bottom,
        0x01,
    };
    return write_register(panel, CMD_RAM_WINDOW, window, sizeof(window));
}

static bool valid_window(unsigned x, unsigned y, unsigned width, unsigned height)
{
    return width > 0 && height > 0 && x % 4 == 0 && width % 4 == 0 &&
           x < HICHI_EPD_WIDTH && width <= HICHI_EPD_WIDTH - x &&
           y < HICHI_EPD_HEIGHT && height <= HICHI_EPD_HEIGHT - y;
}

// Ends the stream even after a failed write so CS is released.
static int stream_rows(hichi_epd_t *panel, const uint8_t *src, size_t stride,
                       size_t row_bytes, unsigned rows)
{
    const hichi_epd_bus_t *bus = panel->bus;
    int result = io(bus->stream_begin(bus->ctx));
    for (unsigned row = 0; result == HICHI_EPD_OK && row < rows; ++row) {
        result = io(bus->stream_write(bus->ctx, src + (size_t)row * stride, row_bytes));
    }
    const int end = io(bus->stream_end(bus->ctx));
    return result != HICHI_EPD_OK ? result : end;
}

// 0x42015b0a: 0x10 then 30,000 bytes of 0x55, without a window command.
static int fill_ram_white(hichi_epd_t *panel)
{
    uint8_t white_row[HICHI_EPD_ROW_BYTES];
    memset(white_row, WHITE_FILL, sizeof(white_row));
    TRY(command(panel, CMD_DATA_START));
    return stream_rows(panel, white_row, 0, sizeof(white_row), HICHI_EPD_HEIGHT);
}

static bool valid_config(const hichi_epd_t *panel)
{
    return panel->pll <= HICHI_EPD_PLL_MAX;
}

static int ensure_initialized(hichi_epd_t *panel)
{
    if (panel->initialized) {
        return HICHI_EPD_OK;
    }
    if (!valid_config(panel)) {
        return HICHI_EPD_ERR_ARG;
    }
    if (panel->hibernating || panel->initial_write) {
        reset_pulse(panel, 20, 2);
        TRY(wait_ready(panel, "reset"));
        panel->hibernating = false;
        panel->powered = false;
    }
    for (size_t i = 0; i < sizeof(init_registers) / sizeof(init_registers[0]); ++i) {
        const register_write_t *reg = &init_registers[i];
        const uint8_t *data = reg->command == CMD_PLL ? &panel->pll : reg->data;
        TRY(write_register(panel, reg->command, data, reg->count));
    }
    if (!panel->powered) {
        TRY(command(panel, CMD_POWER_ON));
        TRY(wait_ready(panel, "power on"));
        panel->powered = true;
    }
    panel->initialized = true;
    return HICHI_EPD_OK;
}

void hichi_epd_init(hichi_epd_t *panel, const hichi_epd_bus_t *bus)
{
    *panel = (hichi_epd_t){
        .bus = bus,
        .busy_timeout_ms = HICHI_EPD_BUSY_TIMEOUT_MS,
        .initial_write = true,
        .pll = HICHI_EPD_PLL_DEFAULT,
    };
}

int hichi_epd_begin(hichi_epd_t *panel)
{
    if (panel == NULL || panel->bus == NULL || !valid_config(panel)) {
        return HICHI_EPD_ERR_ARG;
    }
    panel->bus->set_board_enable(panel->bus->ctx, 1);
    delay(panel, 100);
    reset_pulse(panel, 10, 10);
    panel->initial_write = true;
    panel->initialized = false;
    panel->powered = false;
    panel->hibernating = false;
    return HICHI_EPD_OK;
}

int hichi_epd_write_window(hichi_epd_t *panel, const uint8_t *src, size_t stride,
                           unsigned x, unsigned y, unsigned width, unsigned height)
{
    if (panel == NULL || src == NULL || !valid_window(x, y, width, height) || stride < width / 4) {
        return HICHI_EPD_ERR_ARG;
    }
    TRY(ensure_initialized(panel));
    delay(panel, 1);
    if (panel->initial_write) {
        TRY(fill_ram_white(panel));
        panel->initial_write = false;
    }
    TRY(set_window(panel, x, y, width, height));
    TRY(command(panel, CMD_DATA_START));
    TRY(stream_rows(panel, src, stride, width / 4, height));
    delay(panel, 1);
    return HICHI_EPD_OK;
}

static int refresh(hichi_epd_t *panel, unsigned x, unsigned y, unsigned width, unsigned height,
                   bool partial)
{
    TRY(set_window(panel, x, y, width, height));
    TRY(write_register1(panel, CMD_VCOM_DATA_INTERVAL, partial ? VCOM_PARTIAL : VCOM_FULL));
    TRY(write_register1(panel, CMD_DISPLAY_REFRESH, 0x00));
    delay(panel, 1);
    const int result = wait_ready(panel, partial ? "partial refresh" : "full refresh");
    // Stock re-runs register initialization before the next write.
    panel->initialized = false;
    return result;
}

int hichi_epd_refresh_full(hichi_epd_t *panel)
{
    if (panel == NULL) {
        return HICHI_EPD_ERR_ARG;
    }
    return refresh(panel, 0, 0, HICHI_EPD_WIDTH, HICHI_EPD_HEIGHT, false);
}

int hichi_epd_refresh_window(hichi_epd_t *panel, unsigned x, unsigned y,
                             unsigned width, unsigned height)
{
    if (panel == NULL || !valid_window(x, y, width, height)) {
        return HICHI_EPD_ERR_ARG;
    }
    const bool full = width == HICHI_EPD_WIDTH && height == HICHI_EPD_HEIGHT;
    return refresh(panel, x, y, width, height, !full);
}

int hichi_epd_power_off(hichi_epd_t *panel)
{
    if (panel == NULL) {
        return HICHI_EPD_ERR_ARG;
    }
    if (!panel->powered) {
        return HICHI_EPD_OK;
    }
    TRY(write_register1(panel, CMD_POWER_OFF, 0x00));
    TRY(wait_ready(panel, "power off"));
    panel->powered = false;
    return HICHI_EPD_OK;
}

int hichi_epd_hibernate(hichi_epd_t *panel)
{
    TRY(hichi_epd_power_off(panel));
    // Deviation from stock: the vendor reference waits >= 100 ms after power
    // off before deep sleep. Stock sends 0x07 immediately.
    delay(panel, HICHI_EPD_SLEEP_SETTLE_MS);
    TRY(write_register1(panel, CMD_DEEP_SLEEP, DEEP_SLEEP_CHECK));
    panel->hibernating = true;
    panel->initialized = false;
    return HICHI_EPD_OK;
}

void hichi_epd_board_off(hichi_epd_t *panel)
{
    delay(panel, 100);
    panel->bus->set_board_enable(panel->bus->ctx, 0);
    delay(panel, 500);
}

int hichi_epd_update_cycle(hichi_epd_t *panel, const uint8_t frame[HICHI_EPD_FRAME_BYTES])
{
    if (frame == NULL) {
        return HICHI_EPD_ERR_ARG;
    }
    TRY(hichi_epd_begin(panel));
    TRY(hichi_epd_write_window(panel, frame, HICHI_EPD_ROW_BYTES, 0, 0,
                               HICHI_EPD_WIDTH, HICHI_EPD_HEIGHT));
    TRY(hichi_epd_refresh_full(panel));
    TRY(hichi_epd_power_off(panel));
    TRY(hichi_epd_hibernate(panel));
    hichi_epd_board_off(panel);
    return HICHI_EPD_OK;
}

const char *hichi_epd_err_name(int error)
{
    switch (error) {
    case HICHI_EPD_OK: return "ok";
    case HICHI_EPD_ERR_ARG: return "invalid argument";
    case HICHI_EPD_ERR_IO: return "bus error";
    case HICHI_EPD_ERR_TIMEOUT: return "BUSY timeout";
    default: return "unknown error";
    }
}
