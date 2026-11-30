#pragma once
#define DMA_ATTR
// Real ESP-IDF places this in RTC memory, reloaded on every boot except a
// deep-sleep wake. fake_idf_power_cycle() zeroes this section to match.
#define RTC_DATA_ATTR __attribute__((section("fake_rtc_data")))
