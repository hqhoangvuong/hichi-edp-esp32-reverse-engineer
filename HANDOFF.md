# Hichi Smart Weather — engineering hand-off

**Date:** 2026-11-29 (state updated 2026-11-30)  
**Status:** Verified flash extraction; display protocol statically recovered (HX8717-family candidate); ESP-IDF prototype driver confirmed on the original unit with owner approval; spare-hardware bring-up, logic-analyzer capture and controller identity still open.  
**Goal:** Build a maintainable replacement firmware for the existing ESP32-C3 weather/calendar/photo display, starting with a verified e-paper driver. Exact original source recovery is not required.

## 1. Start here

This document consolidates the investigation, seller schematic, user-reported hardware details and extraction logs. The uploaded dump, extracted application and HTML templates were rechecked during preparation. See `reverse-engineering/EVIDENCE.md` for offsets, hashes and reproduction instructions, `reverse-engineering/DISPLAY-DRIVER.md` for the first task, `reverse-engineering/WEB-AND-APP.md` for recovered behavior, and `AGENTS.md` for the coding-agent instructions.

Confidence conventions: **verified** = directly observed in the binary, schematic or successful user log (identify which); **inferred** = evidence supports but does not prove behavior; **unknown** = needs disassembly, hardware measurement or documentation. A seller schematic is not a physical continuity measurement.

### Current state

| Milestone | State |
|---|---|
| Inspect security / extract full flash | Complete, user logs |
| Verify full dump against flash | Complete, digest matched in esptool |
| Partition and application image integrity | Complete, independently checked |
| Framework and application identity | Identified from binary |
| Recover embedded web templates | Complete, byte-for-byte match |
| Seller schematic / GPIO map | Netlist, redraw and electrical review done (`reverse-engineering/schematic.yaml`, `SCHEMATIC-REVIEW.md`); physical validation pending |
| Rebuild ESP32 loader / import in Ghidra | User confirmed successful |
| Ghidra memory map verification | Complete: all seven segments match the dump; entry disassembles; byte samples match (`display-driver-findings.md`) |
| Ghidra auto-analysis completion flag | Not exposed by the MCP interface; 9,779 functions listed |
| MCP server connection | Working, read-only queries against the open program |
| E-paper driver sequence | Statically recovered: `function-map.md`, `display-driver-findings.md`, `display-init-sequence.json` |
| E-paper controller identity | Vendor reference (Good Display GDEY042F51) states HX8717 and uses the identical init; see `PANEL-RESEARCH.md`. On the owner's panel it is still a candidate: full 15-command init matches GxEPD2 1.6.5 `GxEPD2_420c_GDEY0420F51` (HX8717). Silicon/panel datasheet not confirmed. Hardware read of REV (0x70) = `06 01 01`, matching neither the HX8717 (`06 05 01`) nor the JD79668 (`06 02 01`) documented default |
| Pixel format | Confirmed for stock path: 2 bpp packed, black/white/yellow/red = 0–3; owner-verified orientation test photo |
| Prototype display driver (ESP-IDF 6.1) | Single-file version built and run on the **original** unit with owner approval (this first flash wrote the bootloader, partition table and app; later prototype flashes were app-only): 21.0 s full refresh, 160 ms power-off, hibernate sent, frame-skip cache verified (`prototype/README.md`) |
| Layered driver, graphics/fonts, preview tool | Host-tested; pin-level trace identical to the hardware-tested version and to the evidence JSON. Built with `idf.py` (ESP-IDF 6.1, Windows), no warnings. Run on the **original** unit 2026-11-30 (app-only, owner-approved): 21,012 ms refresh, 160 ms power-off, 100 ms settle confirmed by log timestamps, same-boot skip works; owner visually confirmed the screen. A reset of the unset clock was missed by the 24 h age rule; fixed with a clock run in RTC memory, confirmed on hardware 2026-12-01. `gfx_demo` ran 2026-12-01 (21,018 ms refresh); owner reports the screen matches `tools/epd-preview.html` |
| Sensor / timer-wake prototype | Built; run on original unit; ADC readings logged, not calibrated against meter/thermometer |
| Weather and calendar firmware | Design `docs/superpowers/specs/2026-12-01-weather-calendar-firmware-design.md`; roadmap `docs/superpowers/plans/2026-12-01-station-roadmap.md`. Plan 1 (calendar screen) done: `prototype/components/hichi_station` host-tested; `prototype/station` ran on the original unit 2026-12-01 (app-only, owner-approved): 13,944 ms refresh, owner reports the screen sharp, button confirmed on GPIO2. Plan 2 (time, Wi-Fi, weather): code done; ran on the original unit 2026-12-02 with owner approval and drew the calendar and weather (*hardware test* and *owner report*). Wi-Fi-off, overnight and further logged wakes were skipped by owner decision, so they are unverified. Time sync failed on two of the four wakes that reached it; the cause is unknown. Plan 3 (SHT3x and DS3231, which hold the clock and the indoor reading): code done; ran on the original unit 2026-12-02 (*hardware test*): both modules found, 100 soak reads with 0 errors, DS3231 kept time across an unplug. The thermometer, no-Wi-Fi, missing-module, drift and hourly-wake checks were skipped by owner decision, so they are unverified. Plan 4 (phone setup): code done; ran on the original unit 2026-12-03 (*hardware test*): setup, saving to NVS, restart, the button (short and long) and Wi-Fi with the phone-entered settings worked; most phone-side checks were skipped by owner decision, so they are unverified. Plan 5 item 7 (module power from GPIO0) ran 2026-12-08 and its app (`518fc35`) is the installed app. Airport weather (METAR for the current weather, `docs/superpowers/specs/2026-12-03-airport-weather-design.md`): code done and host-tested, not run on hardware |
| Logic-analyzer capture of stock firmware | Not done |
| Spare-hardware bring-up | Not done (no spare tested) |

## 2. Hardware and acquisition

- ESP32-C3 (QFN32), silicon revision v0.4, RISC-V 32-bit RV32IMC, 160 MHz, 40 MHz crystal, Wi-Fi/BLE, 4 MiB embedded XMC flash.
- Windows COM4, native USB Serial/JTAG, esptool v5.3.1. Secure Boot disabled; Flash Encryption disabled; SPI_BOOT_CRYPT_CNT = 0x0; reported security flags = 0x00000000.
- The stub flasher repeatedly failed at 0x54000 with `Packet content transfer stopped`. Bypassing it using the ROM loader succeeded. The exact underlying transport bug was not established.
- The full 4,194,304-byte read took 296.2 seconds (reported 113.3 kbit/s); subsequent `verify-flash` reported digest matched. No flash writes were needed.

Reproduction commands (PowerShell, read-only):

```powershell
python -m esptool --chip esp32c3 --port COM4 --no-stub get-security-info
python -m esptool --chip esp32c3 --port COM4 --no-stub read-flash --flash-size 4MB 0x0 0x400000 firmware.bin
python -m esptool --chip esp32c3 --port COM4 verify-flash 0x0 firmware.bin
Get-FileHash firmware.bin -Algorithm SHA256
```

Keep two private copies of the verified full dump. Do not overwrite the original or erase NVS. No eFuse writes, flash writes, OTA tests or hardware alterations on the reference unit without owner approval. A full flash dump can contain credentials and device-specific settings. Keep binary artifacts and raw decompiler exports local/private and out of Git; do not print embedded secrets. A restore should only be attempted with explicit approval, using the verified backup and the original device; it is not yet tested.

## 3. Board configuration

Source: seller schematic `IMG_1228.jpeg` (rotated inspection copy available). The EPD ribbon marking was supplied by the owner: **HINK-E042A11-FPC-A0, 4.2 inch B/W/R**. Resolution 400 x 300 is verified from the firmware's image uploader, not from a manufacturer datasheet. Despite the B/W/R marking, the stock driver streams a four-index (black/white/yellow/red) packed frame, and the owner observed all four colors on the stock screen and on the prototype test pattern. Exact panel/controller/variant not confirmed.

| Function | GPIO | Direction / notes |
|---|---:|---|
| NTC temperature ADC | 0 | Analog input; NTC upper leg. On the owner's unit the NTC (TH1) was removed on 2026-12-08 and GPIO0 powers the SHT3x and DS3231 (`prototype/station/README.md`) |
| Battery voltage ADC | 1 | Analog input; 10k/10k divider |
| Button | 2 | Active low, 4.7k pull-up (seller schematic). **GPIO2 confirmed by hardware test 2026-12-01** (`prototype/station` button probe); the "GPIO21" text beside the switch is a drawing error |
| EN label | 3 | Ambiguous standalone label. Stock firmware drives it high at display setup (+100 ms) and may lower it in the sleep path; the prototype mirrors this. Board role unverified |
| EPD SCK | 4 | Output |
| EPD MOSI | 5 | Output |
| EPD DC | 6 | Output |
| EPD RESET | 7 | Output |
| EPD BUSY | 8 | Input; active low (busy while low), from binary and prototype runs |
| GPIO9 | 9 | No external connection shown; boot strap |
| EPD CS | 10 | Output |
| GPIO20/21 | 20/21 | Marked unconnected at module symbol; not the button (hardware test). I2C bus (SDA 20, SCL 21) for the SHT3x (0x44) and DS3231 (0x68) (station plan 3, *hardware test* 2026-12-02) |

GPIO2, GPIO8 and GPIO9 are ESP32-C3 strapping pins: avoid changing external levels during reset. Native USB is already functional; avoid interfering with USB Serial/JTAG. No display MISO shown.

**P2 display connector:** 1=CS/GPIO10, 2=BUSY/GPIO8, 3=RESET/GPIO7, 4=DC/GPIO6, 5=MOSI/GPIO5, 6=SCK/GPIO4, 7=GND, 8=3.3V. Confirm actual connector orientation before probing. P1: pin 1 GND; pin 2 VBat goes to the board's 5V-labelled input and divider. Board regulator, charging circuit, allowable supply range and battery chemistry are not specified; do not infer charging or voltage limits from the drawing.

### Battery measurement

R1 = 10 kΩ (VBat to ADC), R3 = 10 kΩ (ADC to ground). Ideal VBat = 2 × VADC. At 4.2 V the divider alone draws 210 µA. Validate supply range, ADC attenuation, ADC calibration and resistor tolerance against a multimeter. `analogReadMilliVolts(1)` with appropriate attenuation is a starting point, not recovered code. The divider current is continuous if VBat is connected; actual total sleep current remains unknown.

### Thermistor

NTC 100 kΩ from 3.3 V to GPIO0; R4 = 100 kΩ to ground. With measured supply VCC and valid ADC voltage:

```
Rntc = 100000 * (VCC / Vadc - 1)
T_celsius = 1 / (1/298.15 + ln(Rntc / 100000) / B) - 273.15
```

Assumed R25 = 100 kΩ and B = 3950 K are provisional (B unknown; verify R25 rating too). Recover original ADC sampling, attenuation, conversion constants and offset logic. At nominal 25 °C, expected ADC input is about half the supply. Reject out-of-range or saturated readings; account for ESP32-C3 ADC input range and high-impedance divider, and calibrate against a reference thermometer. Firmware control panel has a temperature offset field.

## 4. Firmware and memory map

The application is identifiable as Hichi Smart Weather. Arduino-ESP32 3.3.2 is evidenced by compiled source paths. The app descriptor contains project `arduino-lib-builder`, version `487f743`, ESP-IDF `v5.5.1-255-g07e9bf4970`, date `Sep 30 2025`, time `12:17:04`. These can be SDK/library build metadata rather than the product build date. The original C++ project layout and symbols are not recovered.

| Partition | Offset | Size | Observation |
|---|---|---|---|
| Bootloader region | 0x000000 | 0x8000 | Before partition table; region size, not actual image length |
| Partition table sector | 0x008000 | 0x1000 | MD5 verified |
| nvs | 0x009000 | 0x5000 | Nonempty; private |
| otadata | 0x00E000 | 0x2000 | Nonempty |
| app0 | 0x010000 | 0x1E0000 | Only populated app slot; image length 0x142740 |
| app1 | 0x1F0000 | 0x1E0000 | All 0xFF |
| spiffs | 0x3D0000 | 0x20000 | LittleFS signature; nonempty |
| coredump | 0x3F0000 | 0x10000 | All 0xFF |

Application entry = `0x403807E4`. Import `hichi-app0.bin` for focused application analysis, or inspect existing full dump import. Application binary is 1,320,768 bytes. Do not map raw flash offsets as runtime addresses.

| Segment start | Size | Offset in application file | Interpretation |
|---|---|---|---|
| 0x3C100020 | 0x39B5C | 0x000020 | Flash read-only data |
| 0x3FC91400 | 0x3468 | 0x039B84 | DRAM |
| 0x40380000 | 0x3024 | 0x03CFF4 | IRAM code |
| 0x42000020 | 0xF438C | 0x040020 | Flash executable code |
| 0x40383024 | 0xE224 | 0x1343B4 | IRAM code |
| 0x50000000 | 0x14 | 0x1425E0 | RTC memory |
| 0x50000018 | 0x114 | 0x1425FC | RTC memory |

## 5. Ghidra / agent setup

- Ghidra 12.2 (build 2026-Oct-16), Eclipse Adoptium JDK 25.0.5.1, Windows. Initially the ESP32 loader raised `AbstractMethodError` for `load(Program, Loader.ImporterSettings)` due to loader API mismatch. Rebuilt source against installed Ghidra. A missing `gradle-wrapper.jar` caused `GradleWrapperMain` ClassNotFoundException during setup; the owner subsequently reported successful compilation, import and viewing. No further rebuild is necessary if working. The exact installed extension commit and Gradle version were not confirmed; record them locally.
- Loader: https://github.com/dynacylabs/ghidra-esp32-flash-loader . Retain the locally working ZIP and record its hash, source commit and build command. If needed use Ghidra's native RISC-V ELF import with correctly mapped segments as a fallback; no ELF has been generated.
- Open Window > Memory Map; compare against above. Navigate to entry using G; check architecture and valid instructions; run Auto Analyze and save. ROM ELF and peripheral blocks may be additional. The user has not supplied a screenshot or analysis results yet.
- Suggested MCP extension: https://github.com/symgraph/GhidrAssistMCP/releases . A read-only MCP connection to the open `firmware.bin` program has since been used successfully for the display analysis (see `display-driver-findings.md`); the exact extension build and transport were not recorded here. Bind to loopback only; do not expose to LAN. Keep server read-only initially where possible and use a duplicate analysis project for annotations.
- If the MCP server advertises Streamable HTTP at `http://127.0.0.1:8080/mcp`, configure Windows Codex using `codex mcp add ghidra --url http://127.0.0.1:8080/mcp` and verify via `codex mcp list` and a read-only call (list functions or inspect program). Use actual server endpoint if different. Windows-native Codex is simplest; WSL2 loopback may need network configuration. Antigravity CLI is another option if it supports the server transport; no configuration was tested.
- Reference libraries: https://github.com/espressif/arduino-esp32 (3.3.2), https://github.com/espressif/esp-idf (5.5 lineage), https://github.com/ZinggJM/GxEPD2 (candidate controllers). Compare versions and licenses; do not assume an identical panel or SDK build.

## 6. Development plan and gates

| Phase | Deliverable / exit criteria |
|---|---|
| 0. Evidence setup | Hash inputs, confirm memory map, auto-analysis, MCP connection (or manual alternative), clean private working repo |
| 1. Display reverse engineering | Address-backed command/data traces, SPI mode/rate, BUSY polarity, reset timings, controller-family evidence, image format, refresh and sleep commands; corroborate with capture or verified datasheet where possible |
| 2. Display bring-up | Minimal Arduino firmware on spare equivalent hardware; known safe init/refresh; render all-white, black and red test regions and asymmetric orientation pattern; no hangs; sleep verified |
| 3. Sensors and wake | Calibrated battery and NTC readings; confirm button GPIO and wake behavior; measure idle/deep sleep current |
| 4. Storage and graphics | Validated image format, LittleFS and versioned config; test image decode/render and error recovery |
| 5. Application | Weather + Vietnamese lunar/Gregorian calendar + photo modes; Wi-Fi provisioning; offline handling; scheduling; comparison with stock device |
| 6. OTA / hardening | Authenticated configuration, HTTPS, bounded requests, credential protection, rollback/recovery strategy, tests and documented flashing; only after owner approval on test hardware |

Phase status (2026-11-30): phase 0 complete except the auto-analysis flag; phase 1 statically complete, capture and datasheet outstanding; phase 2 met on the original unit only (owner-approved), spare bring-up and measured sleep current outstanding; phase 3 started (ADC + timer wake logged, uncalibrated; button confirmed on GPIO2 on 2026-12-01); phases 4–6 not started.

The prototypes use **ESP-IDF 6.1** (RISC-V GCC 15.2.0, esptool 5.3.1), not Arduino; see `prototype/README.md` for build commands. The original proposal follows. Proposed framework: Arduino-ESP32 3.3.2 initially to match recovered build, using Arduino CLI or a PlatformIO environment that actually supports that core and target. Pin versions after a build test; official PlatformIO platform compatibility with this specific Arduino version is not assumed. Keep ESP-IDF migration optional. Use a custom driver if no compatible library can be proven; avoid speculative waveform changes.

Suggested repo structure (proposal, not recovered): `src/display`, `src/sensors`, `src/weather`, `src/calendar`, `src/networking`, `src/webserver`, `src/storage`, `src/power`, `include`, `data`, `test`, `reverse-engineering`, `evidence/private` (ignored). Use new or appropriately licensed code/assets. Original frontend templates are evidence, not automatically licensed for redistribution.

Optional later improvements (not baseline requirements): Open-Meteo as alternative to OpenWeatherMap, HTTPS, secure local configuration, Home Assistant/MQTT, configurable layouts, better power scheduling, offline fallback. Keep compatibility and safety first.

## 7. Next actions

The display driver report and a working prototype exist. Remaining work, roughly in priority order:

1. **Power-path safety (SCHEMATIC-REVIEW S-01):** USB 5 V appears on P1 pin 2. Measure before connecting any cell to P1.
2. **Display corroboration:** logic-analyzer capture of stock cold start, full refresh and sleep (procedure in `display-driver-findings.md`); obtain panel/controller documentation for HINK-E042A11-FPC-A0; measure panel sleep current.
3. **Layered driver on hardware:** the display app ran on the original unit (`prototype/README.md`, *Layered driver on COM4*). Owner visually confirmed the screen. The clock-run fix is confirmed on hardware. `prototype/gfx_demo` ran and is installed; the owner reports the screen matches `tools/epd-preview.html`. Compare the photo with `tools/epd-preview.html`. Then, with approval, repeat it on an equivalent spare.
4. **Sensors and wake (phase 3):** calibrate battery and NTC against a meter/thermometer; trace the GPIO3 role. The button is on GPIO2 (hardware test 2026-12-01), so button wake can be enabled.
5. **Weather and calendar firmware:** plan 2's hardware run was cut short by owner decision (`prototype/station/README.md`); watch the time-sync failures there. Plan 3 (SHT3x and DS3231) ran on hardware 2026-12-02 in part (`prototype/station/README.md`); the skipped checks remain. Plan 4 (phone setup) ran on hardware 2026-12-03 in part; the skipped checks remain. Next is plan 5 of `docs/superpowers/plans/2026-12-01-station-roadmap.md`; its item 7 (module power from GPIO0) ran on hardware 2026-12-08: 0 V on the modules in deep sleep, both found; the current saved and the boot-time feed through SCL are not measured. The airport weather (plan `docs/superpowers/plans/2026-12-03-station-airport-weather.md`) is coded and host-tested but not run on hardware; its app refuses the saved settings (version 1), so setup has to be done again after flashing it. Prototype on USB power; keep P1 empty until the battery phase.
6. **Panel care:** 100 ms settle confirmed on hardware; 24 h maximum age works within one clock run; the reset gap found on hardware is fixed with a clock run and confirmed on hardware; the 0–40 °C gate is host-tested only: the station passes the SHT3x temperature since plan 3, but no reading outside the range has occurred. `controller_id` read REV `06 01 01`, which neither datasheet documents (`PANEL-RESEARCH.md`). Faster refresh: no vendor fast mode exists for this panel family; the only documented lever is the frame rate (0x30). The experiment (`prototype/frame_rate_test`) measured 16.1 s at 65 Hz and 13.9 s at 75 Hz against 21.0 s at 50 Hz; the owner reports the 75 Hz image looks the same as 50 Hz. The owner made 75 Hz the driver default (second documented deviation in `check_epd_trace.py`). `gfx_demo` with the 75 Hz default ran on the original unit (13,948 ms refresh); the owner reports the screen looks the same as at 50 Hz. Untested at low temperature. The installed app is now `prototype/station` (plan 4). Its logged refreshes since 2026-12-02 22:28 took 21.9 s instead of 13.9 s; the cause is unknown.
7. Phase 4 onward only after the above.

On 2026-12-02 the original unit's stock partition table and stock NVS were restored from `firmware.bin` with owner approval; the bootloader is still the ESP-IDF one written by the first prototype flash. Any further flash of the original unit needs fresh owner approval and should remain app-only.
