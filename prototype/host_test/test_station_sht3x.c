// Host tests for the SHT3x driver on the fake I2C bus.

#include <stdio.h>
#include <string.h>

#include "check.h"
#include "fake_i2c.h"
#include "station_ds3231.h"
#include "station_sht3x.h"

int check_failures;

static const uint8_t WARM[6] = {0x66, 0xfc, 0x71, 0x9e, 0xb8, 0xa7};  // 25.4 C, 62 %
static const uint8_t COLD[6] = {0x3c, 0xb5, 0xcd, 0xcf, 0x5b, 0x26};  // -3.5 C, 81 %

static fake_i2c_t sht_with(const uint8_t frame[6])
{
    fake_i2c_t f;
    memset(&f, 0, sizeof(f));
    f.sht_address = STATION_SHT3X_ADDRESS;
    memcpy(f.sht_frame, frame, 6);
    return f;
}

// Starts from a filled-in result, so a failure must clear "available" itself.
static station_sht3x_status_t read_sht(fake_i2c_t *f, int16_t offset_c10, station_indoor_t *out)
{
    const station_i2c_t bus = fake_i2c_bus(f);
    *out = (station_indoor_t){true, 999, 99};
    return station_sht3x_read(&bus, offset_c10, out);
}

static void expect_reading(const uint8_t frame[6], int16_t offset_c10, int temp_c10, int humidity)
{
    fake_i2c_t f = sht_with(frame);
    station_indoor_t in;
    CHECK_EQ_INT(read_sht(&f, offset_c10, &in), STATION_SHT3X_OK);
    CHECK(in.available);
    CHECK_EQ_INT(in.temp_c10, temp_c10);
    CHECK_EQ_INT(in.humidity_pct, humidity);
}

static void test_crc(void)
{
    const uint8_t example[2] = {0xbe, 0xef};  // datasheet table 19
    CHECK_EQ_INT(station_sht3x_crc(example, sizeof(example)), 0x92);
    CHECK_EQ_INT(station_sht3x_crc(WARM, 2), 0x71);
}

static void test_decode(void)
{
    static const uint8_t ZERO_C[6] = {0x41, 0xd4, 0x3c, 0x00, 0x00, 0x81};
    static const uint8_t HOT[6] = {0x7d, 0x13, 0xea, 0xff, 0xff, 0xac};
    expect_reading(WARM, 0, 254, 62);
    expect_reading(COLD, 0, -35, 81);
    expect_reading(ZERO_C, 0, 0, 0);
    expect_reading(HOT, 0, 405, 100);
}

static void test_offset(void)
{
    expect_reading(WARM, -12, 242, 62);
    expect_reading(COLD, 40, 5, 81);
}

// The panel limit looks at what the sensor read, not at the corrected value.
static void test_raw_for_the_panel(void)
{
    station_indoor_t in;
    fake_i2c_t f = sht_with(WARM);
    CHECK_EQ_INT(read_sht(&f, 100, &in), STATION_SHT3X_OK);
    CHECK_EQ_INT(in.temp_c10, 354);
    CHECK_EQ_INT(station_indoor_sensor_c10(&in, 100), 254);
    CHECK_EQ_INT(read_sht(&f, -100, &in), STATION_SHT3X_OK);
    CHECK_EQ_INT(station_indoor_sensor_c10(&in, -100), 254);
}

static void test_out_of_range(void)
{
    static const uint8_t MINUS_45[6] = {0x00, 0x00, 0x81, 0x00, 0x00, 0x81};
    static const uint8_t PLUS_130[6] = {0xff, 0xff, 0xac, 0xff, 0xff, 0xac};
    static const uint8_t MINUS_40[6] = {0x07, 0x50, 0x51, 0x00, 0x00, 0x81};
    station_indoor_t in;
    fake_i2c_t low = sht_with(MINUS_45);
    CHECK_EQ_INT(read_sht(&low, 0, &in), STATION_SHT3X_OUT_OF_RANGE);
    CHECK(!in.available);
    fake_i2c_t high = sht_with(PLUS_130);
    CHECK_EQ_INT(read_sht(&high, 0, &in), STATION_SHT3X_OUT_OF_RANGE);
    CHECK(!in.available);
    expect_reading(MINUS_40, 0, -400, 0);
    // The offset must not move a nonsense reading into range.
    fake_i2c_t shifted = sht_with(MINUS_45);
    CHECK_EQ_INT(read_sht(&shifted, 100, &in), STATION_SHT3X_OUT_OF_RANGE);
}

static void test_both_addresses(void)
{
    station_indoor_t in;
    fake_i2c_t f = sht_with(WARM);
    f.sht_address = STATION_SHT3X_ADDRESS_ALT;
    CHECK_EQ_INT(read_sht(&f, 0, &in), STATION_SHT3X_OK);
    CHECK_EQ_INT(in.temp_c10, 254);
}

static void test_busy(void)
{
    station_indoor_t in;
    fake_i2c_t slow = sht_with(WARM);
    slow.sht_busy_reads = 2;
    CHECK_EQ_INT(read_sht(&slow, 0, &in), STATION_SHT3X_OK);
    CHECK_EQ_INT(in.temp_c10, 254);
    CHECK(slow.delayed_ms >= 15);  // longest measurement in the datasheet

    fake_i2c_t stuck = sht_with(WARM);
    stuck.sht_busy_reads = 100;
    CHECK_EQ_INT(read_sht(&stuck, 0, &in), STATION_SHT3X_BUSY);
    CHECK(!in.available);
    CHECK(stuck.delayed_ms <= 400);
}

static void test_bad_crc(void)
{
    station_indoor_t in;
    for (size_t crc_byte = 2; crc_byte <= 5; crc_byte += 3) {  // temperature, then humidity
        fake_i2c_t once = sht_with(WARM);
        once.sht_bad_crc_reads = 1;
        once.sht_bad_crc_byte = crc_byte;
        CHECK_EQ_INT(read_sht(&once, 0, &in), STATION_SHT3X_OK);
        CHECK_EQ_INT(in.temp_c10, 254);
        CHECK_EQ_INT(once.sht_triggers, 2);

        fake_i2c_t always = sht_with(WARM);
        always.sht_bad_crc_reads = 100;
        always.sht_bad_crc_byte = crc_byte;
        CHECK_EQ_INT(read_sht(&always, 0, &in), STATION_SHT3X_BAD_CRC);
        CHECK(!in.available);
    }
}

static void test_absent(void)
{
    static const uint8_t DEC_2[7] = {0x45, 0x30, 0x12, 0x03, 0x02, 0x12, 0x26};
    fake_i2c_t f = sht_with(WARM);
    f.sht_address = 0;
    f.rtc_present = true;
    memcpy(f.rtc, DEC_2, sizeof(DEC_2));
    station_indoor_t in;
    CHECK_EQ_INT(read_sht(&f, 0, &in), STATION_SHT3X_ABSENT);
    CHECK(!in.available);
    const station_i2c_t bus = fake_i2c_bus(&f);
    int64_t utc = 0;
    CHECK_EQ_INT(station_ds3231_read(&bus, &utc), STATION_RTC_OK);
}

static void test_status_text(void)
{
    CHECK(strcmp(station_sht3x_status_text(STATION_SHT3X_OK), "ok") == 0);
    CHECK(strcmp(station_sht3x_status_text(STATION_SHT3X_ABSENT), "absent") == 0);
    CHECK(strcmp(station_sht3x_status_text(STATION_SHT3X_BUSY), "busy") == 0);
    CHECK(strcmp(station_sht3x_status_text(STATION_SHT3X_BAD_CRC), "bad crc") == 0);
    CHECK(strcmp(station_sht3x_status_text(STATION_SHT3X_OUT_OF_RANGE), "out of range") == 0);
}

int main(void)
{
    test_crc();
    test_decode();
    test_offset();
    test_raw_for_the_panel();
    test_out_of_range();
    test_both_addresses();
    test_busy();
    test_bad_crc();
    test_absent();
    test_status_text();
    if (check_failures != 0) {
        fprintf(stderr, "test_station_sht3x: %d check(s) failed\n", check_failures);
        return 1;
    }
    printf("test_station_sht3x: all checks passed\n");
    return 0;
}
