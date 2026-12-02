// Host tests for the AHT20 driver on the fake I2C bus.

#include <stdio.h>
#include <string.h>

#include "check.h"
#include "fake_i2c.h"
#include "station_aht20.h"
#include "station_ds3231.h"

int check_failures;

static const uint8_t WARM[7] = {0x1c, 0x9e, 0xb8, 0x56, 0x08, 0x31, 0xb4};  // 25.4 C, 62 %
static const uint8_t COLD[7] = {0x1c, 0xcf, 0x5c, 0x33, 0xb8, 0x52, 0x28};  // -3.5 C, 81 %

static fake_i2c_t aht_with(const uint8_t frame[7])
{
    fake_i2c_t f;
    memset(&f, 0, sizeof(f));
    f.aht_present = true;
    f.aht_status = 0x1c;
    memcpy(f.aht_frame, frame, 7);
    return f;
}

// Starts from a filled-in result, so a failure must clear "available" itself.
static station_aht20_status_t read_aht(fake_i2c_t *f, int16_t offset_c10, station_indoor_t *out)
{
    const station_i2c_t bus = fake_i2c_bus(f);
    *out = (station_indoor_t){true, 999, 99};
    return station_aht20_read(&bus, offset_c10, out);
}

static void expect_reading(const uint8_t frame[7], int16_t offset_c10, int temp_c10, int humidity)
{
    fake_i2c_t f = aht_with(frame);
    station_indoor_t in;
    CHECK_EQ_INT(read_aht(&f, offset_c10, &in), STATION_AHT20_OK);
    CHECK(in.available);
    CHECK_EQ_INT(in.temp_c10, temp_c10);
    CHECK_EQ_INT(in.humidity_pct, humidity);
}

static void test_crc(void)
{
    const uint8_t check_word[2] = {0xbe, 0xef};
    CHECK_EQ_INT(station_aht20_crc(check_word, sizeof(check_word)), 0x92);
    CHECK_EQ_INT(station_aht20_crc(WARM, 6), 0xb4);
}

static void test_decode(void)
{
    static const uint8_t ZERO_C[7] = {0x1c, 0x00, 0x00, 0x04, 0x00, 0x00, 0x71};
    static const uint8_t HOT[7] = {0x1c, 0xff, 0xff, 0xf7, 0x3d, 0x71, 0x3e};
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

static void test_out_of_range(void)
{
    static const uint8_t RAW_ZERO[7] = {0x1c, 0x00, 0x00, 0x00, 0x00, 0x00, 0x58};  // -50.0 C
    fake_i2c_t f = aht_with(RAW_ZERO);
    station_indoor_t in;
    CHECK_EQ_INT(read_aht(&f, 0, &in), STATION_AHT20_OUT_OF_RANGE);
    CHECK(!in.available);
    // The offset must not move a nonsense reading into range.
    fake_i2c_t shifted = aht_with(RAW_ZERO);
    CHECK_EQ_INT(read_aht(&shifted, 100, &in), STATION_AHT20_OUT_OF_RANGE);
    CHECK(!in.available);
}

static void test_calibration(void)
{
    station_indoor_t in;
    fake_i2c_t ready = aht_with(WARM);
    CHECK_EQ_INT(read_aht(&ready, 0, &in), STATION_AHT20_OK);
    CHECK_EQ_INT(ready.aht_inits, 0);

    fake_i2c_t fresh = aht_with(WARM);
    fresh.aht_status = 0x10;
    CHECK_EQ_INT(read_aht(&fresh, 0, &in), STATION_AHT20_OK);
    CHECK_EQ_INT(fresh.aht_inits, 1);
    CHECK(in.available);

    fake_i2c_t never = aht_with(WARM);
    never.aht_status = 0x10;
    never.aht_never_calibrates = true;
    CHECK_EQ_INT(read_aht(&never, 0, &in), STATION_AHT20_NOT_CALIBRATED);
    CHECK(!in.available);
}

static void test_busy(void)
{
    station_indoor_t in;
    fake_i2c_t slow = aht_with(WARM);
    slow.aht_busy_reads = 2;
    CHECK_EQ_INT(read_aht(&slow, 0, &in), STATION_AHT20_OK);
    CHECK_EQ_INT(in.temp_c10, 254);
    CHECK(slow.delayed_ms >= 80);

    fake_i2c_t stuck = aht_with(WARM);
    stuck.aht_busy_reads = 100;
    CHECK_EQ_INT(read_aht(&stuck, 0, &in), STATION_AHT20_BUSY);
    CHECK(!in.available);
    CHECK(stuck.delayed_ms <= 400);
}

static void test_bad_crc(void)
{
    station_indoor_t in;
    fake_i2c_t once = aht_with(WARM);
    once.aht_bad_crc_reads = 1;
    CHECK_EQ_INT(read_aht(&once, 0, &in), STATION_AHT20_OK);
    CHECK_EQ_INT(in.temp_c10, 254);
    CHECK_EQ_INT(once.aht_triggers, 2);

    fake_i2c_t always = aht_with(WARM);
    always.aht_bad_crc_reads = 100;
    CHECK_EQ_INT(read_aht(&always, 0, &in), STATION_AHT20_BAD_CRC);
    CHECK(!in.available);
}

static void test_absent(void)
{
    static const uint8_t DEC_2[7] = {0x45, 0x30, 0x12, 0x03, 0x02, 0x12, 0x26};
    fake_i2c_t f = aht_with(WARM);
    f.aht_present = false;
    f.rtc_present = true;
    memcpy(f.rtc, DEC_2, sizeof(DEC_2));
    station_indoor_t in;
    CHECK_EQ_INT(read_aht(&f, 0, &in), STATION_AHT20_ABSENT);
    CHECK(!in.available);
    const station_i2c_t bus = fake_i2c_bus(&f);
    int64_t utc = 0;
    CHECK_EQ_INT(station_ds3231_read(&bus, &utc), STATION_RTC_OK);
}

static void test_status_text(void)
{
    CHECK(strcmp(station_aht20_status_text(STATION_AHT20_OK), "ok") == 0);
    CHECK(strcmp(station_aht20_status_text(STATION_AHT20_ABSENT), "absent") == 0);
    CHECK(strcmp(station_aht20_status_text(STATION_AHT20_NOT_CALIBRATED), "not calibrated") == 0);
    CHECK(strcmp(station_aht20_status_text(STATION_AHT20_BUSY), "busy") == 0);
    CHECK(strcmp(station_aht20_status_text(STATION_AHT20_BAD_CRC), "bad crc") == 0);
    CHECK(strcmp(station_aht20_status_text(STATION_AHT20_OUT_OF_RANGE), "out of range") == 0);
}

int main(void)
{
    test_crc();
    test_decode();
    test_offset();
    test_out_of_range();
    test_calibration();
    test_busy();
    test_bad_crc();
    test_absent();
    test_status_text();
    if (check_failures != 0) {
        fprintf(stderr, "test_station_aht20: %d check(s) failed\n", check_failures);
        return 1;
    }
    printf("test_station_aht20: all checks passed\n");
    return 0;
}
