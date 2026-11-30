idf_component_register(SRCS "hichi_display.c" "epd_bus_esp32.c" "epd_panel.c" "frame_update.c"
                       INCLUDE_DIRS "include"
                       PRIV_REQUIRES esp_driver_gpio esp_driver_spi esp_timer heap mbedtls nvs_flash)
