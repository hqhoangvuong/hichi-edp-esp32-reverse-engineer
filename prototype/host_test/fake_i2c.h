#pragma once

// Fake I2C bus with a DS3231 (0x68) and an SHT3x (0x44 or 0x45) for the station tests.

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "station_i2c.h"

enum { FAKE_RTC_ADDRESS = 0x68, FAKE_RTC_REGISTERS = 0x13 };

typedef struct {
    bool rtc_present;
    uint8_t sht_address;  // 0: absent
    uint8_t rtc[FAKE_RTC_REGISTERS];
    bool osf_sticks;            // status bit 7 cannot be cleared
    int rtc_corrupt_writes;     // this many time writes are acknowledged but stored wrong
    uint8_t sht_frame[6];       // returned by a 6-byte read after a trigger
    bool sht_measuring;         // a trigger was written and not read yet
    int sht_busy_reads;         // this many reads are refused (still measuring)
    int sht_bad_crc_reads;      // then this many have a wrong CRC
    size_t sht_bad_crc_byte;    // which CRC byte is wrong: 2 or 5
    int sht_triggers;
    int rtc_reads;
    uint8_t rtc_read_register;
    size_t rtc_read_len;
    int writes;  // acknowledged writes to either device
    uint8_t first_rtc_write[10];
    size_t first_rtc_write_len;
    uint32_t delayed_ms;
} fake_i2c_t;

static inline bool fake_i2c_write(void *ctx, uint8_t address, const uint8_t *data, size_t len)
{
    fake_i2c_t *f = ctx;
    if (address == FAKE_RTC_ADDRESS && f->rtc_present && len >= 1) {
        ++f->writes;
        if (f->first_rtc_write_len == 0 && len <= sizeof(f->first_rtc_write)) {
            memcpy(f->first_rtc_write, data, len);
            f->first_rtc_write_len = len;
        }
        const bool osf = (f->rtc[0x0f] & 0x80) != 0;
        for (size_t i = 1; i < len; ++i) {
            f->rtc[(data[0] + i - 1) % FAKE_RTC_REGISTERS] = data[i];
        }
        if (len == 8 && data[0] == 0 && f->rtc_corrupt_writes > 0) {
            --f->rtc_corrupt_writes;
            f->rtc[5] ^= 0x10;  // December becomes February
        }
        if (f->osf_sticks && osf) {
            f->rtc[0x0f] |= 0x80;
        }
        return true;
    }
    if (f->sht_address != 0 && address == f->sht_address) {
        static const uint8_t TRIGGER[2] = {0x24, 0x00};  // high repeatability, no stretching
        ++f->writes;
        if (len == 2 && memcmp(data, TRIGGER, 2) == 0) {
            ++f->sht_triggers;
            f->sht_measuring = true;
        }
        return true;
    }
    return false;
}

static inline bool fake_i2c_read(void *ctx, uint8_t address, uint8_t *data, size_t len)
{
    fake_i2c_t *f = ctx;
    if (f->sht_address == 0 || address != f->sht_address || !f->sht_measuring ||
        len != sizeof(f->sht_frame)) {
        return false;  // no data without a measurement: the sensor does not acknowledge
    }
    if (f->sht_busy_reads > 0) {
        --f->sht_busy_reads;
        return false;
    }
    f->sht_measuring = false;
    memcpy(data, f->sht_frame, len);
    if (f->sht_bad_crc_reads > 0) {
        --f->sht_bad_crc_reads;
        data[f->sht_bad_crc_byte] = (uint8_t)~data[f->sht_bad_crc_byte];
    }
    return true;
}

static inline bool fake_i2c_write_read(void *ctx, uint8_t address, const uint8_t *tx, size_t tx_len,
                                       uint8_t *rx, size_t rx_len)
{
    fake_i2c_t *f = ctx;
    if (address != FAKE_RTC_ADDRESS || !f->rtc_present || tx_len != 1) {
        return false;
    }
    ++f->rtc_reads;
    f->rtc_read_register = tx[0];
    f->rtc_read_len = rx_len;
    for (size_t i = 0; i < rx_len; ++i) {
        rx[i] = f->rtc[(tx[0] + i) % FAKE_RTC_REGISTERS];
    }
    return true;
}

static inline void fake_i2c_delay_ms(void *ctx, uint32_t ms)
{
    fake_i2c_t *f = ctx;
    f->delayed_ms += ms;
}

static inline station_i2c_t fake_i2c_bus(fake_i2c_t *f)
{
    return (station_i2c_t){
        .ctx = f,
        .write = fake_i2c_write,
        .read = fake_i2c_read,
        .write_read = fake_i2c_write_read,
        .delay_ms = fake_i2c_delay_ms,
    };
}
