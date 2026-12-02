#pragma once

// The station's I2C bus (AHT20 and DS3231): SDA GPIO20, SCL GPIO21, 100 kHz.
// GPIO21 is also UART0 TX, where the ROM and the bootloader print at every
// boot. As SCL that cannot form a START, because SDA idles high meanwhile.

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"
#include "station_i2c.h"

// Opens the bus with the internal pull-ups on and frees it if a device holds
// SDA. *out is always usable: when the bus did not open, its transfers fail.
esp_err_t station_bus_open(station_i2c_t *out);
bool station_bus_probe(uint8_t address);  // 50 ms limit
void station_bus_close(void);             // safe when not open
