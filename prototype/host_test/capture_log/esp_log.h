#pragma once
// Log capture for test_controller_id: ESP_LOGx append to a buffer.
int capture(const char *format, ...);
#define ESP_LOGI(tag, fmt, ...) capture("I %s: " fmt "\n", tag, ##__VA_ARGS__)
#define ESP_LOGW(tag, fmt, ...) capture("W %s: " fmt "\n", tag, ##__VA_ARGS__)
#define ESP_LOGE(tag, fmt, ...) capture("E %s: " fmt "\n", tag, ##__VA_ARGS__)
