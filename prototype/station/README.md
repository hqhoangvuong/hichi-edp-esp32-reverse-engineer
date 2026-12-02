# Station app

This ESP-IDF 6.1 app is the weather and calendar firmware (design: [`docs/superpowers/specs/2026-12-01-weather-calendar-firmware-design.md`](../../docs/superpowers/specs/2026-12-01-weather-calendar-firmware-design.md), roadmap: [`docs/superpowers/plans/2026-12-01-station-roadmap.md`](../../docs/superpowers/plans/2026-12-01-station-roadmap.md)). Since plan 2 it runs on its own on USB power:

1. It wakes on the hour during the active hours (default 06:00–23:00, Vietnam time, UTC+7).
2. It joins Wi-Fi (trying the last access point's channel first), gets the internet time once a day, and downloads the forecast from Open-Meteo over HTTPS. Then it switches the radio off.
3. It draws layout A with [`hichi_station`](../components/hichi_station): today's date, the month with Vietnamese holidays, and the weather. The weather is current conditions, or tomorrow's forecast on the last update of the evening, marked "Offline" when older than 2 hours. The panel is updated with `hichi_display_update()`.
4. It deep-sleeps until the next update. Nothing wakes between the last evening update and the first morning one.

The forecast and the time of the last sync survive deep sleep in RTC memory. After a reset with no internet the clock is unknown: the screen shows "Clock not set" instead of a guessed date and tries again every 15 minutes.

Not yet: indoor temperature and the DS3231 clock (plan 3), birthdays and the phone setup page (plan 4), the battery (plan 5). The battery icon shows external power.

## Settings

Until the setup page exists, the settings come from `idf.py menuconfig` → **Station settings (until the setup page)**: Wi-Fi name and password, the place name shown on screen, latitude and longitude for the forecast (decimal degrees), and the first and last update hour. They are stored in `prototype/station/sdkconfig`, which git ignores; never copy them into `sdkconfig.defaults`. Neither the app nor the Wi-Fi library logs the Wi-Fi name, the password, the router's MAC address or the LAN address (the library's own INFO messages are switched off). The Wi-Fi driver's NVS use and the radio's calibration storage are off, so the stock firmware's NVS data is neither read nor written; the app writes only the display driver's `hichi_epd` record. The radio therefore calibrates fully on each wake.

## Build

```powershell
. 'C:/Espressif/tools/Microsoft.v6.1.PowerShell_profile.ps1'
Set-Location prototype/station
idf.py menuconfig        # once: Station settings
idf.py --no-ccache build
```

`partitions.csv` copies the Hichi's own partition table so the build checks the image against the real 0x1E0000 `app0` slot; with Wi-Fi and TLS the app is about 1.15 MB, more than the 1 MB the default table would allow. The table is only used for the build: flashing stays app-only.

The host renders the same screens: `make -C prototype/host_test demo` writes `build/station_*.bin` for [`tools/epd-preview.html`](../../tools/epd-preview.html), including `station_clock_not_set.bin`.

## Flash (owner approval required for each run)

App-only, keeping the bootloader, partition table and NVS:

```powershell
esptool --chip esp32c3 -p COM4 --after watchdog-reset write-flash 0x10000 build/hichi_station.bin
```

Native USB disappears while the chip sleeps, so a log reader has to reopen COM4 after each wake (and hold DTR/RTS low so opening the port does not reset the chip).

## Log lines

One wake looks like this (values vary):

```
station: wake: cause=timer local=2026-12-02 15:00:03
station: wifi: connected in 850 ms
station: weather: fetched 707 bytes
hichi_epd: full refresh: BUSY released after 13944 ms
station: display: refreshed in 15200 ms
station: sleep: next wake 16:00 (3520 s)
```

`time: synced (clock was off by N ms)` appears on the first update of each day and shows how far the sleep timer drifted since the previous day; after a reset it reads `time: synced (clock was not set)`. `weather: fetched … (main stack: N bytes never used)` shows the stack margin left by TLS. Failures log `wifi: failed (…)`, `time: sync failed (…)`, `weather: fetch failed (…)` or `weather: reply rejected`; the screen is still updated. The last update of the day ends with `, evening screen`.

## Plan 1 run on the original unit (2026-12-01)

Plan 1's build showed a fixed sample screen and probed the button pins. With owner approval, the app was flashed app-only at 0x10000 on COM4 (273,088 bytes, hash verified) and started with `--after watchdog-reset`. The log was captured with DTR and RTS held low, so opening the port did not reset the chip.

- Refresh: `full refresh: BUSY released after 13944 ms`, power-off 154 ms; the app logged `Sample screen refreshed in 15234 ms` (reset, init, transfer, refresh, power-off and settle) (*hardware test*).
- Screen: the owner reports the screen is sharp, including the 9 px text (weekday row, "INDOOR", event names) (*owner report*).
- Button: while the owner pressed the button, GPIO2 read low in 5, 66, 57 and 54 of 600 samples in four 30-second windows and in none of the five windows that followed without presses; GPIO21 read low in none of the nine (*hardware test*). **The button is on GPIO2.** This settles Q1 in `reverse-engineering/schematic.yaml` and S-04 in `SCHEMATIC-REVIEW.md`, and leaves GPIO20/21 free for the I2C bus of plan 3.
