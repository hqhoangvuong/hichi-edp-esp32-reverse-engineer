idf_component_register(SRCS "station_main.c" "button_probe.c" "station_sample.c"
                       INCLUDE_DIRS "."
                       PRIV_REQUIRES hichi_display hichi_gfx hichi_station esp_driver_gpio esp_timer)
