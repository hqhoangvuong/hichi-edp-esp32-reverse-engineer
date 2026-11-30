idf_component_register(SRCS "hichi_display.c"
                       INCLUDE_DIRS "include"
                       PRIV_REQUIRES esp_driver_gpio esp_driver_spi esp_timer heap mbedtls nvs_flash)
