# Station app (plan 1: sample screen and button probe)

This ESP-IDF 6.1 app is the start of the weather and calendar firmware (design: [`docs/superpowers/specs/2026-12-01-weather-calendar-firmware-design.md`](../../docs/superpowers/specs/2026-12-01-weather-calendar-firmware-design.md)). It has no Wi-Fi, clock or sensors yet. It:

1. draws layout A from a fixed sample model (Tuesday 1 December 2026, 14:00, Hanoi, birthdays of Mom and An) with [`hichi_station`](../components/hichi_station) and shows it with `hichi_display_update()` (75 Hz, about 14 s);
2. then, in endless 30-second windows, samples GPIO2 and GPIO21 every 50 ms and logs how often each was low, to settle which pin the button uses (seller schematic: GPIO2, with "GPIO21" written beside the switch).

The probe only reads the two pins, with the internal pull-ups enabled. The console runs on native USB only (`CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG`), so UART0 no longer drives GPIO21. Do not hold the button during reset: GPIO2 is a strapping pin.

The host renders the same frame: `make -C prototype/host_test demo` writes `build/station_sample.bin` (plus six variants) for [`tools/epd-preview.html`](../../tools/epd-preview.html).

## Build

```powershell
. 'C:/Espressif/tools/Microsoft.v6.1.PowerShell_profile.ps1'
Set-Location prototype/station
idf.py --no-ccache build
```

The image is `build/hichi_station.bin` (about 273 KB; the Hichi's `app0` slot is 1.875 MiB).

## Flash (owner approval required for each run)

App-only, keeping the bootloader, partition table and NVS:

```powershell
esptool --chip esp32c3 -p COM4 --after watchdog-reset write-flash 0x10000 build/hichi_station.bin
idf.py -p COM4 monitor --no-reset
```

## Reading the log

`station: Sample screen refreshed in N ms` reports the update. Each window ends with `button probe: GPIO2 low in N of 600 samples, GPIO21 low in K of 600 samples`. Press the button a few times during a window: the pin with many low samples is the button; the other should stay at 0.

## Run on the original unit (2026-12-01)

With owner approval, the app was flashed app-only at 0x10000 on COM4 (273,088 bytes, hash verified) and started with `--after watchdog-reset`. The log was captured with DTR and RTS held low, so opening the port did not reset the chip.

- Refresh: `full refresh: BUSY released after 13944 ms`, power-off 154 ms; the app logged `Sample screen refreshed in 15234 ms` (reset, init, transfer, refresh, power-off and settle) (*hardware test*).
- Screen: the owner reports the screen is sharp, including the 9 px text (weekday row, "INDOOR", event names) (*owner report*).
- Button: while the owner pressed the button, GPIO2 read low in 5, 66, 57 and 54 of 600 samples in four 30-second windows and in none of the five windows that followed without presses; GPIO21 read low in none of the nine (*hardware test*). **The button is on GPIO2.** This settles Q1 in `reverse-engineering/schematic.yaml` and S-04 in `SCHEMATIC-REVIEW.md`, and leaves GPIO20/21 free for the I2C bus of plan 3.
