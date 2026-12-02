// Host tests for the DS3231 driver on the fake I2C bus.

#include <stdio.h>
#include <string.h>

#include "check.h"
#include "fake_i2c.h"
#include "station_ds3231.h"

int check_failures;

enum { UNCHANGED = -1 };

static const uint8_t DEC_2[7] = {0x45, 0x30, 0x12, 0x03, 0x02, 0x12, 0x26};  // 2026-12-02 12:30:45
static const int64_t DEC_2_UTC = 1796214645;
static const uint8_t POWER_UP[7] = {0x00, 0x00, 0x00, 0x01, 0x01, 0x01, 0x00};  // 2000-01-01

static fake_i2c_t rtc_with(const uint8_t time[7], uint8_t status)
{
    fake_i2c_t f;
    memset(&f, 0, sizeof(f));
    f.rtc_present = true;
    memcpy(f.rtc, time, 7);
    f.rtc[0x0e] = 0x1c;
    f.rtc[0x0f] = status;
    return f;
}

static station_rtc_status_t read_rtc(fake_i2c_t *f, int64_t *utc_s)
{
    const station_i2c_t bus = fake_i2c_bus(f);
    *utc_s = UNCHANGED;
    return station_ds3231_read(&bus, utc_s);
}

static void expect_time(const uint8_t time[7], int64_t expected)
{
    fake_i2c_t f = rtc_with(time, 0x00);
    int64_t utc;
    CHECK_EQ_INT(read_rtc(&f, &utc), STATION_RTC_OK);
    CHECK_EQ_INT(utc, expected);
}

static void test_read_ok(void)
{
    expect_time(DEC_2, DEC_2_UTC);
    expect_time((const uint8_t[]){0x59, 0x59, 0x23, 0x04, 0x31, 0x12, 0x26}, 1798761599);
    expect_time((const uint8_t[]){0x00, 0x00, 0x00, 0x02, 0x29, 0x02, 0x28}, 1835395200);
    expect_time((const uint8_t[]){0x59, 0x59, 0x23, 0x05, 0x31, 0x12, 0x60}, 2871763199);
}

// One burst: the chip latches the time on START, so a rollover cannot split it.
static void test_read_is_one_burst(void)
{
    fake_i2c_t f = rtc_with(DEC_2, 0x00);
    int64_t utc;
    read_rtc(&f, &utc);
    CHECK_EQ_INT(f.rtc_reads, 1);
    CHECK_EQ_INT(f.rtc_read_register, 0x00);
    CHECK_EQ_INT(f.rtc_read_len, 16);
}

static void test_read_absent(void)
{
    fake_i2c_t f = rtc_with(DEC_2, 0x00);
    f.rtc_present = false;
    int64_t utc;
    CHECK_EQ_INT(read_rtc(&f, &utc), STATION_RTC_ABSENT);
    CHECK_EQ_INT(utc, UNCHANGED);
}

static void test_read_stopped(void)
{
    int64_t utc;
    fake_i2c_t stopped = rtc_with(DEC_2, 0x80);
    CHECK_EQ_INT(read_rtc(&stopped, &utc), STATION_RTC_STOPPED);
    CHECK_EQ_INT(utc, UNCHANGED);
    fake_i2c_t power_up = rtc_with(POWER_UP, 0x88);
    CHECK_EQ_INT(read_rtc(&power_up, &utc), STATION_RTC_STOPPED);
    CHECK_EQ_INT(utc, UNCHANGED);
}

static void expect_invalid(int reg, uint8_t value, int reg2, uint8_t value2)
{
    fake_i2c_t f = rtc_with(DEC_2, 0x00);
    f.rtc[reg] = value;
    f.rtc[reg2] = value2;
    int64_t utc;
    const station_rtc_status_t status = read_rtc(&f, &utc);
    if (status != STATION_RTC_INVALID) {
        fprintf(stderr, "register 0x%02x = 0x%02x: status %d\n", reg, value, (int)status);
    }
    CHECK_EQ_INT(status, STATION_RTC_INVALID);
    CHECK_EQ_INT(utc, UNCHANGED);
}

static void test_read_invalid(void)
{
    expect_invalid(0, 0x5a, 0, 0x5a);  // not BCD
    expect_invalid(1, 0x60, 1, 0x60);
    expect_invalid(2, 0x52, 2, 0x52);  // 12-hour mode
    expect_invalid(2, 0x24, 2, 0x24);
    expect_invalid(4, 0x00, 4, 0x00);
    expect_invalid(4, 0x30, 5, 0x02);  // 30 February
    expect_invalid(5, 0x13, 5, 0x13);
    expect_invalid(5, 0x92, 5, 0x92);  // century bit
    expect_invalid(6, 0x25, 6, 0x25);  // 2025
    expect_invalid(6, 0x61, 6, 0x61);  // 2061
}

static void test_write(void)
{
    static const uint8_t TIME_WRITE[8] = {0x00, 0x45, 0x30, 0x12, 0x03, 0x02, 0x12, 0x26};
    fake_i2c_t f = rtc_with(POWER_UP, 0x88);
    f.rtc[0x0e] = 0x9c;  // oscillator off on battery: the driver must turn it on
    const station_i2c_t bus = fake_i2c_bus(&f);
    CHECK(station_ds3231_write(&bus, DEC_2_UTC));
    CHECK_EQ_INT(f.first_rtc_write_len, sizeof(TIME_WRITE));
    CHECK(memcmp(f.first_rtc_write, TIME_WRITE, sizeof(TIME_WRITE)) == 0);
    CHECK(memcmp(f.rtc, DEC_2, sizeof(DEC_2)) == 0);
    CHECK_EQ_INT(f.rtc[0x0e], 0x1c);
    CHECK_EQ_INT(f.rtc[0x0f], 0x00);
    int64_t utc;
    CHECK_EQ_INT(read_rtc(&f, &utc), STATION_RTC_OK);
    CHECK_EQ_INT(utc, DEC_2_UTC);
}

static void test_write_rejected(void)
{
    fake_i2c_t absent = rtc_with(DEC_2, 0x00);
    absent.rtc_present = false;
    station_i2c_t bus = fake_i2c_bus(&absent);
    CHECK(!station_ds3231_write(&bus, DEC_2_UTC));

    fake_i2c_t sticks = rtc_with(DEC_2, 0x80);
    sticks.osf_sticks = true;
    bus = fake_i2c_bus(&sticks);
    CHECK(!station_ds3231_write(&bus, DEC_2_UTC));

    fake_i2c_t f = rtc_with(DEC_2, 0x00);
    bus = fake_i2c_bus(&f);
    CHECK(!station_ds3231_write(&bus, 1767225599));  // before 2026
    CHECK(!station_ds3231_write(&bus, 2871763200));  // 2061
    CHECK_EQ_INT(f.writes, 0);
}

// The chip acknowledged, but the stored time is wrong.
static void test_write_corrupted(void)
{
    fake_i2c_t once = rtc_with(POWER_UP, 0x88);
    once.rtc_corrupt_writes = 1;
    station_i2c_t bus = fake_i2c_bus(&once);
    CHECK(station_ds3231_write(&bus, DEC_2_UTC));
    int64_t utc;
    CHECK_EQ_INT(read_rtc(&once, &utc), STATION_RTC_OK);
    CHECK_EQ_INT(utc, DEC_2_UTC);

    fake_i2c_t always = rtc_with(POWER_UP, 0x88);
    always.rtc_corrupt_writes = 100;
    bus = fake_i2c_bus(&always);
    CHECK(!station_ds3231_write(&bus, DEC_2_UTC));
}

static void test_status_text(void)
{
    CHECK(strcmp(station_rtc_status_text(STATION_RTC_OK), "ok") == 0);
    CHECK(strcmp(station_rtc_status_text(STATION_RTC_ABSENT), "absent") == 0);
    CHECK(strcmp(station_rtc_status_text(STATION_RTC_STOPPED), "stopped") == 0);
    CHECK(strcmp(station_rtc_status_text(STATION_RTC_INVALID), "invalid") == 0);
}

int main(void)
{
    test_read_ok();
    test_read_is_one_burst();
    test_read_absent();
    test_read_stopped();
    test_read_invalid();
    test_write();
    test_write_rejected();
    test_write_corrupted();
    test_status_text();
    if (check_failures != 0) {
        fprintf(stderr, "test_station_ds3231: %d check(s) failed\n", check_failures);
        return 1;
    }
    printf("test_station_ds3231: all checks passed\n");
    return 0;
}
