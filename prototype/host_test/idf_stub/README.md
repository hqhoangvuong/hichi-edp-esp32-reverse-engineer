Minimal stand-ins for the ESP-IDF 6.1 headers used by `components/hichi_display`,
so its ESP32 layer can be compiled and run on a host against `fake_idf.c`.
Only the declarations the driver uses are present. They follow the ESP-IDF
signatures but are not a substitute for building with `idf.py`.
