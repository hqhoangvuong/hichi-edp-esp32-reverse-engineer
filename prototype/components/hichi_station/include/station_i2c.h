#pragma once

// I2C access for the station's sensor drivers, as callbacks so that they run
// on the device (station_bus.c) and on the host tests' fake bus. Plain C.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// The transfer functions return true when the device acknowledged every byte.
typedef struct {
    void *ctx;
    bool (*write)(void *ctx, uint8_t address, const uint8_t *data, size_t len);
    bool (*read)(void *ctx, uint8_t address, uint8_t *data, size_t len);
    // Write, then read after a repeated START.
    bool (*write_read)(void *ctx, uint8_t address, const uint8_t *tx, size_t tx_len, uint8_t *rx,
                       size_t rx_len);
    void (*delay_ms)(void *ctx, uint32_t ms);
} station_i2c_t;

#ifdef __cplusplus
}
#endif
