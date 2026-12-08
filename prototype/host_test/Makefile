# Host tests for the display driver and graphics library (no ESP-IDF needed).
#   make test      build and run all tests
#   make demo      render demo and station frames to build/*.bin for tools/epd-preview.html
CC ?= cc
ROOT := ../..
DISPLAY := ../components/hichi_display
GFX := ../components/hichi_gfx
DEMO := ../gfx_demo/main
STATION := ../components/hichi_station
STATION_APP := ../station/main
CFLAGS ?= -std=c11 -O1 -g -Wall -Wextra -Werror -Wshadow -Wconversion -Wno-sign-conversion \
          -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer
CPPFLAGS += -I$(DISPLAY)/include -I$(DISPLAY) -I$(GFX)/include -I$(GFX)/fonts -I$(DEMO) \
            -I$(STATION)/include -I$(STATION) -I$(STATION)/third_party/jsmn -I$(STATION_APP)
BUILD := build

PANEL_SRCS := test_panel.c mock_bus.c $(DISPLAY)/epd_panel.c $(DISPLAY)/frame_update.c
ESP_SRCS := test_esp32_layer.c fake_idf.c $(DISPLAY)/hichi_display.c $(DISPLAY)/epd_bus_esp32.c \
            $(DISPLAY)/epd_panel.c $(DISPLAY)/frame_update.c
GFX_CORE := $(GFX)/gfx.c $(GFX)/text.c $(wildcard $(GFX)/fonts/*.c)
GFX_LIB := $(GFX_CORE) $(DEMO)/demo_screen.c
# prototype/components/hichi_station plus the sample model shared with the station app.
STATION_LIB := $(wildcard $(STATION)/*.c) $(wildcard $(STATION_APP)/station_sample.c) $(GFX_CORE)
STATION_TESTS := test_station_date test_station_events test_station_icons test_station_screen \
                 test_station_schedule test_station_forecast test_station_ds3231 \
                 test_station_sht3x test_station_clock test_station_settings \
                 test_station_setup_form test_station_setup_page \
                 test_station_setup_screen test_station_button test_station_dns \
                 test_station_metar
HEADERS := $(wildcard *.h $(DISPLAY)/include/*.h $(DISPLAY)/*.h $(GFX)/include/*.h \
                      $(GFX)/fonts/*.h $(DEMO)/*.h $(STATION)/include/*.h $(STATION)/*.h \
                      $(STATION_APP)/*.h)

.PHONY: test demo clean
test: $(BUILD)/test_panel $(BUILD)/test_esp32_layer $(BUILD)/test_controller_id $(BUILD)/test_gfx \
      $(addprefix $(BUILD)/,$(STATION_TESTS)) demo
	$(BUILD)/test_panel $(BUILD)/cold_cycle.trace
	python3 -I $(ROOT)/tools/check_epd_trace.py $(BUILD)/cold_cycle.trace
	$(BUILD)/test_esp32_layer $(BUILD)/esp32_pins.trace 2>/dev/null
	python3 -I $(ROOT)/tools/check_epd_trace.py $(BUILD)/esp32_pins.trace
	$(BUILD)/test_controller_id
	$(BUILD)/test_gfx
	for t in $(STATION_TESTS); do $(BUILD)/$$t || exit 1; done
	python3 -I $(ROOT)/tools/test_gen_lunar_holidays.py
	node $(ROOT)/tools/test_epd_preview.mjs $(BUILD)/test_pattern.bin

demo: $(BUILD)/render_demo $(BUILD)/render_station
	$(BUILD)/render_demo $(BUILD)
	$(BUILD)/render_station $(BUILD)

$(BUILD)/test_panel: $(PANEL_SRCS) $(HEADERS) | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $(PANEL_SRCS)

# The ESP32 layer compiled against idf_stub/ headers and run on fake_idf.c.
$(BUILD)/test_esp32_layer: $(ESP_SRCS) fake_idf.h $(HEADERS) $(wildcard idf_stub/*.h idf_stub/*/*.h) | $(BUILD)
	$(CC) $(CPPFLAGS) -Iidf_stub -std=gnu17 $(filter-out -std=c11,$(CFLAGS)) -o $@ $(ESP_SRCS)

# prototype/controller_id against a pin-level controller model.
$(BUILD)/test_controller_id: test_controller_id.c ../controller_id/main/controller_id.c check.h $(wildcard idf_stub/*.h idf_stub/*/*.h capture_log/*.h) | $(BUILD)
	$(CC) -Icapture_log -Iidf_stub -std=gnu17 $(filter-out -std=c11,$(CFLAGS)) -o $@ test_controller_id.c ../controller_id/main/controller_id.c

$(BUILD)/test_gfx: test_gfx.c $(GFX_LIB) $(HEADERS) | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ test_gfx.c $(GFX_LIB)

$(BUILD)/render_demo: render_demo.c $(GFX_LIB) $(HEADERS) | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ render_demo.c $(GFX_LIB)

$(BUILD)/render_station: render_station.c $(STATION_LIB) $(HEADERS) | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ render_station.c $(STATION_LIB)

$(BUILD)/test_station_%: test_station_%.c $(STATION_LIB) $(HEADERS) | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(STATION_LIB)

$(BUILD):
	mkdir -p $@

clean:
	rm -rf $(BUILD)
