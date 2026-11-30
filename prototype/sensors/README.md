# Hichi sensor and timer-wake prototype

This separate ESP-IDF 6.1 application logs ADC readings on GPIO1 for battery voltage and GPIO0 for the thermistor. It averages 32 samples per channel and uses the ESP32-C3 curve-fitting ADC calibration. Battery conversion assumes the schematic's 10 kΩ/10 kΩ divider. Temperature uses a provisional 3.3 V supply, 100 kΩ divider and R25, and 3950 K beta. Compare the input readings and converted values with a multimeter and reference thermometer before treating them as calibrated board measurements.

The ESP32 enters deep sleep for 60 seconds, wakes on the timer and repeats. Allow the native USB serial port to reconnect after wake. Look for `Wake cause=timer` and `Entering deep sleep for 60 seconds` on subsequent cycles. Panel behavior and button wake are outside this test. GPIO2 is the leading button candidate, but should be verified physically before enabling button wake. This app does not change the board's display GPIO or access NVS.

## Build

From the repository root in PowerShell:

```powershell
. 'C:/Espressif/tools/Microsoft.v6.1.PowerShell_profile.ps1'
Set-Location prototype/sensors
idf.py --no-ccache build
```

The resulting app is `build/hichi_sensor_prototype.bin`, built for ESP32-C3 with 4 MiB flash. For the already provisioned Hichi, any authorized hardware test should update only the app and preserve the existing bootloader, partition table, and NVS.

## Hardware measurements

Compare battery millivolts against a meter at VBat and compare the thermistor temperature after the board and thermometer stabilize at the same ambient temperature. Confirm at least two timer wakes before measuring current. For board sleep current, measure at the board supply with USB disconnected and account for the continuous divider current.

## Original Hichi test

The app-only flash on COM4 verified successfully. The initial boot and two timer wakes each logged entry into 60-second deep sleep. With USB connected, GPIO1 read 2546–2549 mV and exceeded the prototype's 2500 mV bound, so it withheld the battery estimate. GPIO0 read 1852–1870 mV, corresponding to a provisional 30.6–31.2 °C. The actual VBat, reference temperature, and sleep current were not measured.
