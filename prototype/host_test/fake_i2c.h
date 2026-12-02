#pragma once

// Fake I2C bus with a DS3231 (0x68) and an AHT20 (0x38) for the station tests.

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "station_i2c.h"

enum { FAKE_RTC_ADDRESS = 0x68, FAKE_AHT_ADDRESS = 0x38, FAKE_RTC_REGISTERS = 0x13 };

typedef struct {
    bool rtc_present, aht_present;
    uint8_t rtc[FAKE_RTC_REGISTERS];
    bool osf_sticks;            // status bit 7 cannot be cleared
    int rtc_corrupt_writes;     // this many time writes are acknowledged but stored wrong
    uint8_t aht_status;         // returned by a 1-byte read
    bool aht_never_calibrates;  // the init command does not set bit 3
    uint8_t aht_frame[7];       // returned by a 7-byte read
    int aht_busy_reads;         // this many 7-byte reads report busy
    int aht_bad_crc_reads;      // then this many have a wrong CRC
    int aht_triggers, aht_inits;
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
    if (address == FAKE_AHT_ADDRESS && f->aht_present) {
        static const uint8_t INIT[3] = {0xbe, 0x08, 0x00};
        static const uint8_t TRIGGER[3] = {0xac, 0x33, 0x00};
        ++f->writes;
        if (len == 3 && memcmp(data, INIT, 3) == 0) {
            ++f->aht_inits;
            if (!f->aht_never_calibrates) {
                f->aht_status |= 0x08;
            }
        } else if (len == 3 && memcmp(data, TRIGGER, 3) == 0) {
            ++f->aht_triggers;
        }
        return true;
    }
    return false;
}

static inline bool fake_i2c_read(void *ctx, uint8_t address, uint8_t *data, size_t len)
{
    fake_i2c_t *f = ctx;
    if (address != FAKE_AHT_ADDRESS || !f->aht_present) {
        return false;
    }
    if (len == 1) {
        data[0] = f->aht_status;
        return true;
    }
    if (len != sizeof(f->aht_frame)) {
        return false;
    }
    memcpy(data, f->aht_frame, len);
    if (f->aht_busy_reads > 0) {
        --f->aht_busy_reads;
        data[0] |= 0x80;
    } else if (f->aht_bad_crc_reads > 0) {
        --f->aht_bad_crc_reads;
        data[6] = (uint8_t)~data[6];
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
