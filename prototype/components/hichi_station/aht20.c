#include "station_aht20.h"

#include <stdbool.h>

enum {
    STATUS_BUSY = 0x80,
    STATUS_CALIBRATED = 0x08,
    INIT_WAIT_MS = 10,
    MEASURE_WAIT_MS = 80,
    POLL_WAIT_MS = 10,
    POLLS = 5,
    MEASUREMENTS = 2,
    FRAME_LEN = 7,  // status, 20-bit humidity, 20-bit temperature, CRC
    RAW_ONE = 1 << 20,
    MIN_C10 = -400,
    MAX_C10 = 850,
};

const char *station_aht20_status_text(station_aht20_status_t s)
{
    switch (s) {
    case STATION_AHT20_OK:
        return "ok";
    case STATION_AHT20_ABSENT:
        return "absent";
    case STATION_AHT20_NOT_CALIBRATED:
        return "not calibrated";
    case STATION_AHT20_BUSY:
        return "busy";
    case STATION_AHT20_BAD_CRC:
        return "bad crc";
    case STATION_AHT20_OUT_OF_RANGE:
        return "out of range";
    default:
        return "unknown";
    }
}

uint8_t station_aht20_crc(const uint8_t *data, size_t len)
{
    uint8_t crc = 0xff;
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; ++bit) {
            crc = (uint8_t)((crc & 0x80) != 0 ? crc << 1 ^ 0x31 : crc << 1);
        }
    }
    return crc;
}

static station_aht20_status_t calibrate(const station_i2c_t *bus)
{
    static const uint8_t INIT[] = {0xbe, 0x08, 0x00};
    uint8_t status = 0;
    if (!bus->read(bus->ctx, STATION_AHT20_ADDRESS, &status, 1)) {
        return STATION_AHT20_ABSENT;
    }
    if ((status & STATUS_CALIBRATED) != 0) {
        return STATION_AHT20_OK;
    }
    if (!bus->write(bus->ctx, STATION_AHT20_ADDRESS, INIT, sizeof(INIT))) {
        return STATION_AHT20_ABSENT;
    }
    bus->delay_ms(bus->ctx, INIT_WAIT_MS);
    if (!bus->read(bus->ctx, STATION_AHT20_ADDRESS, &status, 1)) {
        return STATION_AHT20_ABSENT;
    }
    return (status & STATUS_CALIBRATED) != 0 ? STATION_AHT20_OK : STATION_AHT20_NOT_CALIBRATED;
}

static station_aht20_status_t measure(const station_i2c_t *bus, uint8_t frame[FRAME_LEN])
{
    static const uint8_t TRIGGER[] = {0xac, 0x33, 0x00};
    if (!bus->write(bus->ctx, STATION_AHT20_ADDRESS, TRIGGER, sizeof(TRIGGER))) {
        return STATION_AHT20_ABSENT;
    }
    bus->delay_ms(bus->ctx, MEASURE_WAIT_MS);
    for (int poll = 0; poll < POLLS; ++poll) {
        if (!bus->read(bus->ctx, STATION_AHT20_ADDRESS, frame, FRAME_LEN)) {
            return STATION_AHT20_ABSENT;
        }
        if ((frame[0] & STATUS_BUSY) == 0) {
            return station_aht20_crc(frame, FRAME_LEN - 1) == frame[FRAME_LEN - 1]
                       ? STATION_AHT20_OK
                       : STATION_AHT20_BAD_CRC;
        }
        bus->delay_ms(bus->ctx, POLL_WAIT_MS);
    }
    return STATION_AHT20_BUSY;
}

station_aht20_status_t station_aht20_read(const station_i2c_t *bus, int16_t offset_c10,
                                          station_indoor_t *out)
{
    *out = (station_indoor_t){.available = false};
    uint8_t frame[FRAME_LEN];
    station_aht20_status_t status = calibrate(bus);
    if (status != STATION_AHT20_OK) {
        return status;
    }
    for (int i = 0; i < MEASUREMENTS; ++i) {
        status = measure(bus, frame);
        if (status == STATION_AHT20_OK || status == STATION_AHT20_ABSENT) {
            break;
        }
    }
    if (status != STATION_AHT20_OK) {
        return status;
    }
    const uint32_t humidity =
        (uint32_t)frame[1] << 12 | (uint32_t)frame[2] << 4 | (uint32_t)frame[3] >> 4;
    const uint32_t temperature =
        ((uint32_t)frame[3] & 0x0f) << 16 | (uint32_t)frame[4] << 8 | (uint32_t)frame[5];
    const int temp_c10 = (int)((temperature * 2000 + RAW_ONE / 2) / RAW_ONE) - 500;
    if (temp_c10 < MIN_C10 || temp_c10 > MAX_C10) {
        return STATION_AHT20_OUT_OF_RANGE;
    }
    out->available = true;
    out->temp_c10 = (int16_t)(temp_c10 + offset_c10);
    out->humidity_pct = (uint8_t)((humidity * 100 + RAW_ONE / 2) / RAW_ONE);
    return STATION_AHT20_OK;
}
