# Station app

This ESP-IDF 6.1 app is the weather and calendar firmware (design: [`docs/superpowers/specs/2026-12-01-weather-calendar-firmware-design.md`](../../docs/superpowers/specs/2026-12-01-weather-calendar-firmware-design.md), roadmap: [`docs/superpowers/plans/2026-12-01-station-roadmap.md`](../../docs/superpowers/plans/2026-12-01-station-roadmap.md)). It runs on its own on USB power:

1. It wakes on the hour during the active hours (default 06:00–23:00, Vietnam time, UTC+7).
2. It switches the modules on through GPIO0 (see below), then reads the SHT3x (before Wi-Fi warms the board) and the DS3231, and sets its clock from the DS3231. If the sleep timer woke it a little early (up to 5 minutes), it waits for the hour with the radio off.
3. It joins Wi-Fi (trying the last access point's channel first), gets the internet time once a day (and writes it to the DS3231), and downloads the forecast from Open-Meteo over HTTPS. When an airport is set, it then downloads that airport's latest report (METAR) from aviationweather.gov: a report at most 90 minutes old replaces the current temperature, and its thunderstorm, rain, drizzle or fog replaces the current sky; with none of these, Open-Meteo's wet sky becomes Cloudy. Today's high and low widen to take in the report's temperature ([airport weather design](../../docs/superpowers/specs/2026-12-03-airport-weather-design.md)). Then it switches the radio off.
4. It draws layout A with [`hichi_station`](../components/hichi_station): today's date, the month with Vietnamese holidays, the indoor temperature and humidity, and the weather. The weather is current conditions, or tomorrow's forecast on the last update of the evening, marked "Offline" when older than 2 hours. The panel is updated with `hichi_display_update()`, which gets the SHT3x's own reading (without the display offset) and defers outside 0–40 °C.
5. It deep-sleeps until the next update. Nothing wakes between the last evening update and the first morning one.

The forecast and the time of the last sync survive deep sleep in RTC memory. The DS3231 holds UTC and keeps the date through resets. If it is missing, its stop flag or a bad value says its time was lost, its last write failed, or it is behind the last internet sync, its date is never used: the ESP32's own clock carries on if it was still running, and internet time is asked for at once when the DS3231 needs repair. With neither, after a reset, the clock is unknown: the screen shows "Clock not set" instead of a guessed date and tries again every 2 minutes.

A missing SHT3x hides the indoor block.

Not yet: the battery (plan 5). The battery icon shows external power.

## SHT3x and DS3231

The owner's sensor module is an SHT3x (*owner report*, 2026-12-02), not the AHT20 of the design.

| Module | VCC | GND | SDA | SCL | Address |
|---|---|---|---|---|---|
| SHT3x | GPIO0 (or 3.3 V) | GND | GPIO20 | GPIO21 | 0x44 (or 0x45) |
| DS3231 | GPIO0 (or 3.3 V) | GND | GPIO20 | GPIO21 | 0x68 |

Use 3.3 V, never 5 V, and one pair of pull-ups (2.0–4.7 kΩ). Keep SCL on GPIO21: the ROM and the bootloader print on that pin at every boot, which cannot form a START on SCL but could on SDA (*inference*). `STATION_BUS_SOAK_READS` checks on the hardware that the two modules do not disturb each other.

**Power from GPIO0 (for the battery; on the original unit since 2026-12-08, see the run below).** The modules' VCC can go to GPIO0 instead of 3.3 V, so that they are off in deep sleep; GND, SDA and SCL stay as they are. The NTC (TH1, between 3.3 V and GPIO0) must come off first; keep R4 (100 kΩ from GPIO0 to ground), which holds VCC at 0 V while GPIO0 is not driven: GPIO0 has no internal pull-up or pull-down at reset (ESP32-C3 datasheet v2.5, p. 16). The app drives GPIO0 high as its first step and, before deep sleep, closes the bus and leaves GPIO0, SDA and SCL as inputs without pull-ups (the I2C driver leaves its internal pull-ups on when it lets go). The DS3231 keeps time on its coin cell meanwhile (*hardware test*: it kept time with USB unplugged, plan 3). The same app runs on the 3.3 V wiring: a GPIO0 driven high only pushes 33 µA into R4 there (*inference*). Open: GPIO21 is driven high from reset as UART0 TX (datasheet p. 17), before the app runs, so on every boot it feeds the switched-off modules through SCL for a moment; Sensirion asks for SDA and SCL to be off with VDD (SHT3x-DIS datasheet, December 2022, p. 12). How much that matters and the DS3231's start-up time (its datasheet could not be read) are not measured.

## Phone setup

It ran on the original unit on 2026-12-03 (see the run below); what the owner's phone showed is not recorded.

Setup opens on the first boot without saved settings (once per reset), after holding the button for at least 3 seconds, and at every boot with `STATION_FORCE_SETUP`. A short press refreshes the screen at once. Do not hold the button while plugging in.

1. The e-paper shows a network name, a random password and an address. The network is WPA2, on channel 6, for at most two phones, and closes after 10 minutes.
2. Join it; the page opens by itself on most phones, otherwise open `http://192.168.4.1`. The page is plain HTML and asks for Wi-Fi, city or coordinates, place name, airport code (four letters such as `VVTS`, empty for none), hours, temperature offset, holidays and birthdays (one per line, `14/12 Name` or `14/12/1960 Name`, up to 30).
3. After "Saved. The station restarts." the station restarts with the new settings. A mistake shows the page again with everything that was typed, except the password, and the reason. The saved password is never shown; leave the field empty to keep it if the network name is the same.

The page has no login: the random password on the e-paper is the gate. Setup that times out returns to the normal cycle. The button wakes the station from deep sleep (GPIO2, active low); a button held at sleep time is left out of the wake sources for that sleep.

## Settings

Wi-Fi, place, coordinates, airport, active hours, holidays, birthdays and the indoor temperature offset are set from the phone and kept in NVS (namespace `station`, key `cfg`, one versioned record, now version 2). The airport came with version 2; a version 1 record (saved by the apps up to commit `518fc35`) is refused without migration, so the first boot after the update uses the defaults and opens setup, and everything has to be entered again. The app image holds no network name or password. NVS is never erased; the stock firmware's keys are neither read nor written, and without a usable NVS the defaults apply and saving reports the error. Neither the app nor the Wi-Fi library logs the Wi-Fi name, the password, the router's MAC address or the LAN address. The Wi-Fi driver's own NVS use and the radio's calibration storage are off, so the radio calibrates fully on each wake.

With no saved settings the station still shows the calendar when the DS3231 has the time; otherwise it says "Clock not set" and "Hold the button for 3 seconds to set up", and looks again after an hour.

`idf.py menuconfig` -> **Station** has two development options: `STATION_FORCE_SETUP` (open setup at every boot) and `STATION_BUS_SOAK_READS` (I2C soak test at every wake, 0 for normal use).

## Build

```powershell
. 'C:/Espressif/tools/Microsoft.v6.1.PowerShell_profile.ps1'
Set-Location prototype/station
idf.py --no-ccache build
```

`partitions.csv` copies the Hichi's own partition table so the build checks the image against the real 0x1E0000 `app0` slot; with Wi-Fi and TLS the app is about 1.17 MB, more than the 1 MB the default table would allow. The table is only used for the build: flashing stays app-only.

The host renders the same screens: `make -C prototype/host_test demo` writes `build/station_*.bin` for [`tools/epd-preview.html`](../../tools/epd-preview.html), including `station_clock_not_set.bin`.

## Flash (owner approval required for each run)

App-only, keeping the bootloader, partition table and NVS. Before the first flash of a unit, read its table at 0x8000: an image over 1 MB does not fit ESP-IDF's default table (1 MB `factory`).

```powershell
esptool --chip esp32c3 -p COM4 --after watchdog-reset write-flash 0x10000 build/hichi_station.bin
```

Native USB disappears while the chip sleeps, so a log reader has to reopen COM4 after each wake (and hold DTR/RTS low so opening the port does not reset the chip).

## Log lines

One wake looks like this (values vary):

```
station: i2c: sht3x=found at 0x44 ds3231=found (answered N ms after power-on)
station: indoor: 25.4 C, 62 %
station: clock: ds3231 (system clock was off by 812 ms)
station: wake: cause=timer local=2026-12-02 15:00:03
station: wifi: connected in 850 ms, signal -61 dBm
station: weather: fetched 707 bytes
station: airport: VVTS 27 C, report 12 min old
hichi_epd: full refresh: BUSY released after 13944 ms
station: display: refreshed in 15200 ms
station: sleep: next wake 16:00 (3520 s)
```

`settings: none`, `settings: using the defaults (…)`, `setup: access point up`, `setup: saved, restarting`, `setup: timeout`, `setup: failed (…)`, `wake: cause=button` and `settings: saved, N of M NVS entries free` belong to setup and settings. `time: synced (clock was off by N ms)` appears on the first update of each day and shows how far the DS3231 was off (without a DS3231, the ESP32's own clock), followed by `clock: ds3231 set` or `clock: ds3231 set failed`. After a reset it also appears, and reads `time: synced (clock was not set)` only when no clock was usable. `weather: fetched … (main stack: N bytes never used)` shows the stack margin left by TLS. Without a usable module the first lines read `i2c: … missing` or `i2c: failed (…)`, `indoor: unavailable (…)`, and `clock: system (ds3231 …)` or `clock: unknown (ds3231 …)`. `ds3231 not believed` means it answers, but its last write failed or it is behind the last internet sync. `wake: early, waiting N s` is the wait for the hour. The soak test, when switched on, runs at every wake (about 110 s for 100 reads) and logs `soak: N reads, sht3x errors A, ds3231 errors D, ds3231 stopped S`; only a run with `stopped 0` says anything about the DS3231's data. The `airport:` line appears only when an airport is set and the forecast downloaded; it names the airport, the report's temperature and its age. Failures log `wifi: failed (…)`, `time: sync failed (…)`, `weather: fetch failed (…)`, `weather: reply rejected`, `airport: fetch failed (…)` or `airport: report rejected` (Open-Meteo's values are shown then); the screen is still updated. The last update of the day ends with `, evening screen`.

## Module power run on the original unit (2026-12-08)

The owner removed the NTC (TH1) and moved both modules' VCC to GPIO0 before the flash (*owner report*). With owner approval the build of commit `518fc35` was flashed app-only at 0x10000 on COM4 (same chip and stock partition table checked read-only first, image hash-verified). *Hardware test* unless marked.

- Button wake at 00:43: `i2c: sht3x=found at 0x44 ds3231=found (answered 0 ms after power-on)`, indoor 31.0 °C and 72 %, `clock: ds3231`, Wi-Fi in 4,262 ms, time synced on the first attempt with the DS3231 off by 767 ms, `clock: ds3231 set`, 703 bytes of weather, full refresh 13,946 ms. The two lines after the refresh (display total and next wake) were not captured.
- The DS3231 kept time on its coin cell through about 4 minutes of deep sleep with GPIO0 off (the 767 ms above).
- VCC of the modules reads 0 V while the station sleeps (*owner measured*, multimeter).
- "0 ms" means the DS3231 answered the first probe, within 1 ms of GPIO0 going high. That does not tell a fast start-up from modules already fed through SCL (GPIO21) during the boot; the boot-time feed is not measured, and neither is the current saved (USB power).
- The capture right after the flash's watchdog reset lost most lines; the button wake was logged with the reader already running.

## Plan 4 run on the original unit (2026-12-03)

With owner approval the build was flashed app-only at 0x10000 on COM4 (same chip and stock partition table checked read-only first, image hash-verified). *Hardware test* unless marked. The rest of the plan's hardware run was **skipped by owner decision** and is not verified: a page opening by itself and the phone used, the error page after a mistake, what the calendar showed, the values filled in again on the second page, two phones, holding the button for exactly 3 s or 15 s, a wrong Wi-Fi password, settings across a power cut, and the 10-minute timeout.

- First boot without settings: `settings: none`, the setup screen drawn, `setup: access point up` 27 s after the reset.
- First save: `settings: saved, 456 of 630 NVS entries free`, restart, then Wi-Fi in 4,224 ms at -64 dBm with the password typed on the phone, time synced on the first attempt, 704 bytes of weather and a screen refresh. The settings came back from NVS after the software restart.
- Button: a short press logged `wake: cause=button` and refreshed at once (Wi-Fi 1,953 ms); a hold was recognised as a long press and opened setup again. A second save (457 of 630 entries free) restarted into Wi-Fi at -69 dBm, synced and drew the screen. Saving twice did not use up NVS space.
- Panel: the five logged refreshes took 21,926–21,932 ms, as in Plan 3.
- Log privacy: no access-point name, MAC or IP-assignment line, and not the network's name (compared with the network the PC was on). The Wi-Fi password could not be compared, as it was not known to the check; no log statement in the code prints a setting. Log: private.

## Plan 3 run on the original unit (2026-12-02)

With owner approval the test and normal builds were flashed app-only at 0x10000 on COM4 (same chip and stock partition table checked read-only first, images hash-verified). *Hardware test* unless marked. The other steps of the plan's hardware run (thermometer comparison, clock without Wi-Fi, unplugging a module, daily drift, two logged hourly wakes) were **skipped by owner decision** and are not verified. The logs stay private.

- Sensor: the module is an SHT3x, not the AHT20 of the design (*owner report*). The AHT20 driver had got no answer at 0x38 on any boot of the first test build. The SHT3x driver found it at 0x44; a soak of 100 reads had 0 errors.
- DS3231: found, 100 reads with 0 errors and the time advancing. A first module with the stop flag set was set from the internet (`clock: ds3231 set`) and its time read back. It kept the time while USB was unplugged (the boot at 22:38) and over two flash resets: `clock: ds3231`, read before Wi-Fi.
- Indoor: 31.9–32.3 °C, 66–67 % (22:53–23:34), not compared with a thermometer; the owner's local forecast showed 34 °C and there was no heating or cooling (*owner report*).
- Time: synced on four of five wakes that tried; off by 508, 69 and 1,177 ms against the internet on the last three. The failure and Plan 2's are not explained. Wi-Fi connected in 4,282, 1,945, 4,267, 4,261 and 4,276 ms.
- Time sync, diagnostics build (2026-12-02, 23:22–23:34, 9 wakes after replugs): each of the three attempts asks another server (`pool.ntp.org`, `time.cloudflare.com`, `time.google.com`), Wi-Fi power saving is off while awake, and the log shows the signal and the attempt. All 7 wakes with Wi-Fi synced, six on the first attempt; at 23:26 the pool timed out with its name resolved and Cloudflare answered on the second. The cause of the earlier failures is not proven: both changes were made at once and the sample is small. Power saving off costs battery life (plan 5). Two wakes had no Wi-Fi (`ESP_FAIL`, `ESP_ERR_TIMEOUT`); the clock came from the DS3231 and the first of them refreshed the screen (the log ends before the second). The owner had not switched 2.4 GHz off (*owner report*), so these were real Wi-Fi failures, after the signal had fallen from −62 to about −70 dBm; the cause is not known.
- Panel: all five logged refreshes took 21,924–21,926 ms (Plan 2: 13,946 and 13,948 ms, and one of 21,923 ms). The cause is not known. The owner has not reported on the image of this run.
- Schedule: at 23:00 it planned 06:00 and drew the evening screen. The 06:00 wake and the early-wake wait have not been observed.
- The owner removed the DS3231's coin-cell charging part (*owner report*). Not confirmed: whether both pull-up pairs (4.7 kΩ on the DS3231, 10 kΩ on the sensor; *owner measured*) are fitted, and the SDA and SCL voltages.
- Log privacy: no Wi-Fi name, password or MAC address in the logs.

## Plan 2 run on the original unit (2026-12-02)

With owner approval, the original unit (ESP32-C3 rev v0.4) was flashed on COM4 and its log captured with DTR/RTS low from 19:12 to 19:30. The remaining steps of the plan's hardware run (two logged hourly wakes, a wake with Wi-Fi off, the 23:00 and 06:00 overnight check) were **skipped by owner decision** on 2026-12-02; they are not verified. All results below are *hardware test* unless marked.

- Device layout: before the run the device held ESP-IDF's default partition table (1 MB `factory`) and the `prototype/build` bootloader; `prototype/README.md` records that the first prototype flash wrote the bootloader and table. With owner approval, the stock table was written at 0x8000 and the stock NVS (0x9000–0xDFFF) restored, both from `firmware.bin`. With the stock table NVS had no free page (`ESP_ERR_NVS_NO_FREE_PAGES`), so the display driver could not start; the stock NVS gave one back. The bootloader is still ESP-IDF's. The app slot is `app0`.
- Wi-Fi: 2.4 GHz had to be on (the ESP32-C3 has no 5 GHz; the first attempt failed with it off, *owner report* for the router setting). Then connected in 8,709, 3,799, 3,787 and 1,387 ms.
- Time: synced at 19:16 (about 3 s) and 19:29 (about 10 s, on a later try), failed at 19:20 (one 10 s try) and 19:26 (three 8 s tries). The cause is not known. The retry and the 2-minute interval came from this run (`c4756c8`).
- Weather: 705 and 704 bytes over HTTPS, certificate validated; main stack 4,208 and 4,192 bytes never used.
- Refresh: 13,946 and 13,948 ms (display step 15,253 and 15,232 ms), power-off 154 ms, panel hibernated. One refresh at 19:26 took 21,923 ms; the cause is not known.
- Schedule: at 19:29 it set the next wake to 20:00. The log capture was stopped at 19:40:54, so the 20:00 wake has no log. Windows recorded the USB device arriving at 19:59:51 and leaving at 20:00:15, and the owner reports the screen showed 20:00 with the weather (*owner report*).
- Screen: the owner reports the 19:29 screen showed the calendar and weather (*owner report*).
- Log privacy: no Wi-Fi name, password or MAC address in the captured log.

## Plan 1 run on the original unit (2026-12-01)

Plan 1's build showed a fixed sample screen and probed the button pins. With owner approval, the app was flashed app-only at 0x10000 on COM4 (273,088 bytes, hash verified) and started with `--after watchdog-reset`. The log was captured with DTR and RTS held low, so opening the port did not reset the chip.

- Refresh: `full refresh: BUSY released after 13944 ms`, power-off 154 ms; the app logged `Sample screen refreshed in 15234 ms` (reset, init, transfer, refresh, power-off and settle) (*hardware test*).
- Screen: the owner reports the screen is sharp, including the 9 px text (weekday row, "INDOOR", event names) (*owner report*).
- Button: while the owner pressed the button, GPIO2 read low in 5, 66, 57 and 54 of 600 samples in four 30-second windows and in none of the five windows that followed without presses; GPIO21 read low in none of the nine (*hardware test*). **The button is on GPIO2.** This settles Q1 in `reverse-engineering/schematic.yaml` and S-04 in `SCHEMATIC-REVIEW.md`, and leaves GPIO20/21 free for the I2C bus of plan 3.
