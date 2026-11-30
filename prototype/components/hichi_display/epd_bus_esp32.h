#pragma once

#include "driver/spi_master.h"
#include "esp_err.h"
#include "hichi_epd.h"

// ESP32-C3 wiring from the stock firmware (0x420024ee, 0x420025ca).
// SPI2, 4 MHz, mode 0, MSB first, software CS, no MISO.
typedef struct {
    spi_device_handle_t spi;
    uint8_t *bounce;        // DMA-capable chunk buffer for streams
    esp_err_t last_error;   // first bus error, for reporting
    hichi_epd_bus_t bus;
} hichi_epd_esp32_t;

// Initializes GPIO and the SPI bus and fills dev->bus. On failure everything
// acquired so far is released.
esp_err_t hichi_epd_esp32_open(hichi_epd_esp32_t *dev);

// Releases the SPI device, bus and bounce buffer. Leaves pin levels as they are.
esp_err_t hichi_epd_esp32_close(hichi_epd_esp32_t *dev);

// Maps a panel-layer error to esp_err_t, preferring the recorded bus error.
esp_err_t hichi_epd_esp32_error(const hichi_epd_esp32_t *dev, int epd_error);
