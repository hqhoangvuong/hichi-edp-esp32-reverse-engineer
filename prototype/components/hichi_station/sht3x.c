#include "station_sht3x.h"

#include <stdbool.h>

enum {
    MEASURE_WAIT_MS = 20,  // the datasheet's longest measurement is 15 ms
    POLL_WAIT_MS = 10,
    POLLS = 5,
    MEASUREMENTS = 2,
    FRAME_LEN = 6,  // temperature, CRC, humidity, CRC
    RAW_MAX = 65535,
    MIN_C10 = -400,
    MAX_C10 = 1250,
};

const char *station_sht3x_status_text(station_sht3x_status_t s)
{
    switch (s) {
    case STATION_SHT3X_OK:
        return "ok";
    case STATION_SHT3X_ABSENT:
        return "absent";
    case STATION_SHT3X_BUSY:
        return "busy";
    case STATION_SHT3X_BAD_CRC:
        return "bad crc";
    case STATION_SHT3X_OUT_OF_RANGE:
        return "out of range";
    default:
        return "unknown";
    }
}

uint8_t station_sht3x_crc(const uint8_t *data, size_t len)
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

int16_t station_indoor_sensor_c10(const station_indoor_t *in, int16_t offset_c10)
{
    return (int16_t)(in->temp_c10 - offset_c10);
}

// Starts a measurement at either address; 0 when neither answers.
static uint8_t trigger(const station_i2c_t *bus)
{
    static const uint8_t COMMAND[] = {0x24, 0x00};  // high repeatability, no clock stretching
    static const uint8_t ADDRESSES[] = {STATION_SHT3X_ADDRESS, STATION_SHT3X_ADDRESS_ALT};
    for (size_t i = 0; i < sizeof(ADDRESSES); ++i) {
        if (bus->write(bus->ctx, ADDRESSES[i], COMMAND, sizeof(COMMAND))) {
            return ADDRESSES[i];
        }
    }
    return 0;
}

static station_sht3x_status_t measure(const station_i2c_t *bus, uint8_t frame[FRAME_LEN])
{
    const uint8_t address = trigger(bus);
    if (address == 0) {
        return STATION_SHT3X_ABSENT;
    }
    bus->delay_ms(bus->ctx, MEASURE_WAIT_MS);
    for (int poll = 0; poll < POLLS; ++poll) {
        // Not acknowledged while it measures.
        if (bus->read(bus->ctx, address, frame, FRAME_LEN)) {
            return station_sht3x_crc(frame, 2) == frame[2] &&
                           station_sht3x_crc(frame + 3, 2) == frame[5]
                       ? STATION_SHT3X_OK
                       : STATION_SHT3X_BAD_CRC;
        }
        bus->delay_ms(bus->ctx, POLL_WAIT_MS);
    }
    return STATION_SHT3X_BUSY;
}

station_sht3x_status_t station_sht3x_read(const station_i2c_t *bus, int16_t offset_c10,
                                          station_indoor_t *out)
{
    *out = (station_indoor_t){.available = false};
    uint8_t frame[FRAME_LEN];
    station_sht3x_status_t status = STATION_SHT3X_ABSENT;
    for (int i = 0; i < MEASUREMENTS; ++i) {
        status = measure(bus, frame);
        if (status == STATION_SHT3X_OK || status == STATION_SHT3X_ABSENT) {
            break;
        }
    }
    if (status != STATION_SHT3X_OK) {
        return status;
    }
    const uint32_t temperature = (uint32_t)frame[0] << 8 | frame[1];
    const uint32_t humidity = (uint32_t)frame[3] << 8 | frame[4];
    const int temp_c10 = (int)((temperature * 1750 + RAW_MAX / 2) / RAW_MAX) - 450;
    if (temp_c10 < MIN_C10 || temp_c10 > MAX_C10) {
        return STATION_SHT3X_OUT_OF_RANGE;
    }
    out->available = true;
    out->temp_c10 = (int16_t)(temp_c10 + offset_c10);
    out->humidity_pct = (uint8_t)((humidity * 100 + RAW_MAX / 2) / RAW_MAX);
    return STATION_SHT3X_OK;
}
