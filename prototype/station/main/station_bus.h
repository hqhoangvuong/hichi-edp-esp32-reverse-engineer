#pragma once

// The station's I2C bus (SHT3x and DS3231): SDA GPIO20, SCL GPIO21, 100 kHz.
// GPIO21 is also UART0 TX, where the ROM and the bootloader print at every
// boot. As SCL that cannot form a START, because SDA idles high meanwhile.

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"
#include "station_i2c.h"

// The modules' VCC can come from GPIO0, so that they are off in deep sleep
// (owner's wiring for battery life, with the NTC removed; R4, 100 kOhm to
// ground, holds VCC at 0 V while GPIO0 is not driven). On the older wiring,
// with VCC on 3.3 V, driving GPIO0 is harmless: the NTC's other end is 3.3 V
// and R4 takes 33 uA.

// Drives GPIO0 high and notes the time.
void station_bus_power_on(void);
// Closes the bus, then leaves GPIO0, SDA and SCL as inputs without pull-ups,
// so that nothing feeds the modules in deep sleep.
void station_bus_power_off(void);

// Opens the bus with the internal pull-ups on and frees it if a device holds
// SDA. *out is always usable: when the bus did not open, its transfers fail.
esp_err_t station_bus_open(station_i2c_t *out);
bool station_bus_probe(uint8_t address);  // 50 ms limit
// Probes address until it answers; returns the ms from station_bus_power_on()
// to the answer, or -1 when limit_ms passed first, the bus is stuck or not open.
int station_bus_wait_ms(uint8_t address, int limit_ms);
void station_bus_close(void);             // safe when not open
