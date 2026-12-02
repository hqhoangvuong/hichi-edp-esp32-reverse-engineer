idf_component_register(SRCS "button_wake.c" "setup_portal.c" "station_main.c" "station_sample.c" "wifi_link.c" "weather_fetch.c"
                            "time_sync.c" "station_bus.c" "settings_store.c" "setup_portal.c" "button_wake.c"
                       INCLUDE_DIRS "."
                       PRIV_REQUIRES hichi_display hichi_gfx hichi_station esp_timer esp_wifi
                                     esp_netif esp_event esp_http_client esp-tls mbedtls
                                     esp_driver_i2c nvs_flash esp_http_server esp_driver_gpio
                                     bootloader_support)
