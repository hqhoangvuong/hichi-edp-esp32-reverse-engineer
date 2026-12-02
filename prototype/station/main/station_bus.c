#include "station_bus.h"

#include "driver/i2c_master.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "station_ds3231.h"
#include "station_sht3x.h"

enum {
    PIN_SDA = 20,
    PIN_SCL = 21,
    SCL_HZ = 100000,
    TRANSFER_TIMEOUT_MS = 100,
    PROBE_TIMEOUT_MS = 50,
    DEVICE_COUNT = 3,
};

static const uint8_t ADDRESSES[DEVICE_COUNT] = {STATION_SHT3X_ADDRESS, STATION_SHT3X_ADDRESS_ALT,
                                                STATION_DS3231_ADDRESS};

static i2c_master_bus_handle_t s_bus;
static i2c_master_dev_handle_t s_devices[DEVICE_COUNT];

static i2c_master_dev_handle_t device(uint8_t address)
{
    for (int i = 0; i < DEVICE_COUNT; ++i) {
        if (ADDRESSES[i] == address) {
            return s_devices[i];
        }
    }
    return NULL;
}

static bool bus_write(void *ctx, uint8_t address, const uint8_t *data, size_t len)
{
    (void)ctx;
    const i2c_master_dev_handle_t d = device(address);
    return d != NULL && i2c_master_transmit(d, data, len, TRANSFER_TIMEOUT_MS) == ESP_OK;
}

static bool bus_read(void *ctx, uint8_t address, uint8_t *data, size_t len)
{
    (void)ctx;
    const i2c_master_dev_handle_t d = device(address);
    return d != NULL && i2c_master_receive(d, data, len, TRANSFER_TIMEOUT_MS) == ESP_OK;
}

static bool bus_write_read(void *ctx, uint8_t address, const uint8_t *tx, size_t tx_len, uint8_t *rx,
                           size_t rx_len)
{
    (void)ctx;
    const i2c_master_dev_handle_t d = device(address);
    return d != NULL &&
           i2c_master_transmit_receive(d, tx, tx_len, rx, rx_len, TRANSFER_TIMEOUT_MS) == ESP_OK;
}

static void bus_delay_ms(void *ctx, uint32_t ms)
{
    (void)ctx;
    vTaskDelay(pdMS_TO_TICKS(ms) + 1);  // at least ms
}

esp_err_t station_bus_open(station_i2c_t *out)
{
    *out = (station_i2c_t){
        .write = bus_write,
        .read = bus_read,
        .write_read = bus_write_read,
        .delay_ms = bus_delay_ms,
    };
    const i2c_master_bus_config_t bus_config = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = PIN_SDA,
        .scl_io_num = PIN_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    esp_err_t err = i2c_new_master_bus(&bus_config, &s_bus);
    if (err != ESP_OK) {
        s_bus = NULL;
        return err;
    }
    // A device stopped mid-read by a reset may still hold SDA low.
    err = i2c_master_bus_reset(s_bus);
    for (int i = 0; err == ESP_OK && i < DEVICE_COUNT; ++i) {
        const i2c_device_config_t device_config = {
            .dev_addr_length = I2C_ADDR_BIT_LEN_7,
            .device_address = ADDRESSES[i],
            .scl_speed_hz = SCL_HZ,
        };
        err = i2c_master_bus_add_device(s_bus, &device_config, &s_devices[i]);
    }
    if (err != ESP_OK) {
        station_bus_close();
    }
    return err;
}

bool station_bus_probe(uint8_t address)
{
    return s_bus != NULL && i2c_master_probe(s_bus, address, PROBE_TIMEOUT_MS) == ESP_OK;
}

void station_bus_close(void)
{
    if (s_bus == NULL) {
        return;
    }
    // The driver refuses to delete a bus with devices attached.
    for (int i = 0; i < DEVICE_COUNT; ++i) {
        if (s_devices[i] != NULL) {
            i2c_master_bus_rm_device(s_devices[i]);
            s_devices[i] = NULL;
        }
    }
    i2c_del_master_bus(s_bus);
    s_bus = NULL;
}
