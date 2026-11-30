#pragma once

// Panel protocol for the Hichi 4.2-inch 400 x 300 four-colour e-paper panel.
//
// This layer is plain C with no ESP-IDF dependency. It talks to hardware only
// through hichi_epd_bus_t, so the exact command/data/delay stream can be
// recorded and checked on a host against reverse-engineering/
// display-init-sequence.json. Every command byte, data byte, delay and flag
// transition below is taken from the stock firmware analysis; addresses refer
// to reverse-engineering/function-map.md. The controller is an HX8717-family
// candidate, not a confirmed part.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    HICHI_EPD_WIDTH = 400,
    HICHI_EPD_HEIGHT = 300,
    HICHI_EPD_ROW_BYTES = HICHI_EPD_WIDTH / 4,
    HICHI_EPD_FRAME_BYTES = HICHI_EPD_ROW_BYTES * HICHI_EPD_HEIGHT,
    // Stock constructor value 50,000,000 us (0x420155fc).
    HICHI_EPD_BUSY_TIMEOUT_MS = 50000,
    // BUSY (GPIO8) reads low while the panel is busy (0x420153fe).
    HICHI_EPD_BUSY_ACTIVE_LEVEL = 0,
    // Wait between power-off completion and deep sleep. Not in the stock
    // firmware; Good Display's GDEY042F51 reference code calls it "necessary,
    // 100 ms at least" (reverse-engineering/PANEL-RESEARCH.md).
    HICHI_EPD_SLEEP_SETTLE_MS = 100,
    // PLL (0x30): FR[2:0] = 010, 50 Hz, dynamic frame rate off (0x420158e8).
    // HX8717/JD79668 document FR 000..111 = 12.5, 25, 50, 65, 75, 85, 100,
    // 120 Hz.
    HICHI_EPD_PLL_STOCK = 0x02,
    // Driver default: 75 Hz. Deviation from stock chosen by the owner on
    // 2026-12-01: refresh 13.9 s instead of 21.0 s, and the 75 Hz image looked
    // the same as 50 Hz on the original unit (PANEL-RESEARCH.md, "Faster
    // refresh"). Untested at low temperature.
    HICHI_EPD_PLL_DEFAULT = 0x04,
    HICHI_EPD_PLL_MAX = 0x07,
};

typedef enum {
    HICHI_EPD_OK = 0,
    HICHI_EPD_ERR_ARG = -1,
    HICHI_EPD_ERR_IO = -2,
    HICHI_EPD_ERR_TIMEOUT = -3,
} hichi_epd_err_t;

// Hardware access. Callbacks returning int report 0 on success.
typedef struct {
    void *ctx;
    // DC low, CS pulse around one byte, then DC high (0x420154d8).
    int (*command)(void *ctx, uint8_t command);
    // DC high, one CS pulse per byte (0x4201554c).
    int (*data)(void *ctx, uint8_t value);
    // DC high and CS held low from begin to end (0x4201559c / 0x420155d4).
    int (*stream_begin)(void *ctx);
    int (*stream_write)(void *ctx, const uint8_t *bytes, size_t count);
    int (*stream_end)(void *ctx);
    void (*set_reset)(void *ctx, int level);
    // GPIO3. Driven like stock; board-level role unverified.
    void (*set_board_enable)(void *ctx, int level);
    int (*busy_level)(void *ctx);
    void (*delay_ms)(void *ctx, uint32_t milliseconds);
    int64_t (*now_us)(void *ctx);
    // Optional. Called after every BUSY wait.
    void (*busy_report)(void *ctx, const char *phase, uint32_t elapsed_ms, bool timed_out);
} hichi_epd_bus_t;

// Mirrors the stock driver's state flags.
typedef struct {
    const hichi_epd_bus_t *bus;
    uint32_t busy_timeout_ms;
    bool initial_write;  // next write must clear panel RAM to white first
    bool initialized;    // registers written since the last refresh
    bool powered;        // 0x04 issued and not yet followed by 0x02
    bool hibernating;    // 0x07 issued; next init must reset first
    // Value sent with 0x30 during init. hichi_epd_init() sets
    // HICHI_EPD_PLL_DEFAULT; only the frame-rate experiment changes it.
    // Values above HICHI_EPD_PLL_MAX are rejected before anything is sent.
    uint8_t pll;
} hichi_epd_t;

void hichi_epd_init(hichi_epd_t *panel, const hichi_epd_bus_t *bus);

// Board enable high, 100 ms, base reset (RESET high 10, low 2, high 10 ms).
// Re-arms the initial white fill (0x420025ca / 0x42015258).
int hichi_epd_begin(hichi_epd_t *panel);

// Writes a packed region to panel RAM. x and width must be multiples of four.
// Rows are read from src with the given stride in bytes. Initializes the
// panel registers and powers it on first when needed (0x420158e8, 0x4201603e).
int hichi_epd_write_window(hichi_epd_t *panel, const uint8_t *src, size_t stride,
                           unsigned x, unsigned y, unsigned width, unsigned height);

// Full-screen refresh, 0x50 0x37 then 0x12 (0x4201574a / 0x42015640).
int hichi_epd_refresh_full(hichi_epd_t *panel);

// Region refresh. Uses the partial flag 0x97 unless the region is the whole
// screen. Measured on the original unit: no faster than a full refresh.
int hichi_epd_refresh_window(hichi_epd_t *panel, unsigned x, unsigned y,
                             unsigned width, unsigned height);

// 0x02 0x00 and BUSY wait, only if powered (0x42015876).
int hichi_epd_power_off(hichi_epd_t *panel);

// Power off, wait HICHI_EPD_SLEEP_SETTLE_MS, then 0x07 0xA5 (0x420158b4 plus
// the vendor-reference settle delay).
int hichi_epd_hibernate(hichi_epd_t *panel);

// Application sleep tail: 100 ms, board enable low, 500 ms (0x42007ce0).
void hichi_epd_board_off(hichi_epd_t *panel);

// Complete stock cold-boot update: begin, write the whole frame, full refresh,
// power off, hibernate, board off. Stops at the first error without sending
// further panel commands.
int hichi_epd_update_cycle(hichi_epd_t *panel, const uint8_t frame[HICHI_EPD_FRAME_BYTES]);

const char *hichi_epd_err_name(int error);

#ifdef __cplusplus
}
#endif
