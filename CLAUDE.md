# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## What this repo is

Reverse engineering of the stock firmware of a "Hichi Smart Weather" ESP32-C3 device (4.2" 400×300 e-paper, four-color) plus an ESP-IDF replacement firmware: `prototype/station`, a Vietnamese weather and calendar station, and the prototypes that led to it. **`AGENTS.md` is the binding rule set** (safety, evidence, licensing) — read it first, then `HANDOFF.md` and the `reverse-engineering/*.md` docs it names.

`HANDOFF.md` §1 (milestone table) and §7 (next actions) track current project state; keep them updated when milestones change. Detailed hardware test outcomes are recorded in `prototype/README.md`, `prototype/station/README.md` and `prototype/sensors/README.md`.

## Layout

- `reverse-engineering/` — evidence-backed findings. `display-init-sequence.json` is the machine-readable command/data/delay sequence with `source` addresses and `confidence` per step; `function-map.md` maps Ghidra runtime addresses to roles. `schematic.yaml` is the single source of truth for the seller-schematic netlist (redraw SVG/PNG is derived from it).
- `tools/` — read-only checkers: `verify_firmware.py` (checks the private dump against the known SHA-256, partition MD5, app integrity; standard library), `check_schematic.py` (validates `schematic.yaml`; needs PyYAML) and `check_epd_trace.py` (compares host-test traces with the evidence JSON). Generators: `gen_fonts.py` (see `hichi_gfx`) and `gen_lunar_holidays.py`, which writes `hichi_station/lunar_holidays.c` (`--check` exits 1 if the file is stale; tested by `test_gen_lunar_holidays.py` against `lunar_holidays_expected.csv`).
- `prototype/` — ESP-IDF 6.1 projects for ESP32-C3, 4 MiB flash:
  - `components/hichi_display/` — the driver, in layers. `epd_panel.c` (API `include/hichi_epd.h`) holds the whole stock protocol: commands, data, delays, BUSY waits and the stock flags `initial_write/initialized/powered/hibernating`. `frame_update.c` holds the frame-cache decision. Both are plain C and use only callbacks. `epd_bus_esp32.c` (SPI2 at 4 MHz, mode 0, software CS, 4 KiB DMA bounce buffer) and `hichi_display.c` (NVS digest, public API) are the only ESP-IDF code. Public API: `hichi_display_update(frame, 30000, &options, &outcome)`, which adds an optional ambient temperature (no refresh outside 0–40 °C) and a maximum age (default 24 h), and `hichi_display_show(frame, 30000, &refreshed)`. The frame is row-major, 2 bits/pixel, leftmost pixel in bits 7:6; indices are black=0, white=1, yellow=2, red=3. The refresh is skipped if the frame's SHA-256 matches the `frame_v3` record (digest + `time()` stamp + clock run) in NVS namespace `hichi_epd`, the record is younger than the maximum age, and its clock run equals the current one. The run is an `RTC_DATA_ATTR` value: it survives deep sleep and is 0 after any other reset, which starts a new run so a reset always refreshes once. A clock that went backwards also counts as expired. The digest is invalidated before the panel is touched and saved only after refresh + power-off + hibernate succeed. Pins: SCK4 MOSI5 CS10 DC6 RST7 BUSY8 (active low, 50 s timeout). GPIO3 is driven like stock, but its board role is unverified.
  - `components/hichi_gfx/` — plain-C drawing and UTF-8 text on the same frame. `fonts/` is **generated** by `tools/gen_fonts.py` from Noto Sans (OFL, see `fonts/OFL.txt`); do not hand-edit it. Combining marks are composed through tables the generator emits.
  - `components/hichi_station/` — plain-C station logic, no ESP-IDF: dates and Vietnamese lunar holidays (`lunar_holidays.c` is **generated**), events, schedule, Open-Meteo forecast and METAR parsing (shared JSON helpers in `json_doc.c`, MIT `third_party/jsmn`), SHT3x and DS3231 drivers behind the `station_i2c_t` callbacks, the versioned settings record, the setup form, page, screen and captive-portal DNS reply, the button decision and the screen layout.
  - `station/` — the weather and calendar firmware (ESP-IDF app with its own `partitions.csv`): Wi-Fi, time sync, HTTPS fetches, NVS settings (namespace `station`, key `cfg`), the setup access point and the sleep cycle. On the owner's unit GPIO0 powers the SHT3x and DS3231 (NTC removed); I2C is SDA 20, SCL 21. See its README.
  - `main/` (display test app, `HICHI_REGION_BENCHMARK` option), `counter/`, `gfx_demo/`, `sensors/`, `controller_id/` and `frame_rate_test/` are separate IDF apps. `controller_id` is a read-only, bit-banged register read (REV/LPD/TSC) to identify the controller chip. `frame_rate_test` shows a test image at 65, 75 and then 50 Hz through `hichi_display_frame_rate_test()`, which changes only the PLL (0x30) byte; normal code sends the default `0x04` (75 Hz, `HICHI_EPD_PLL_DEFAULT`) instead of the stock `0x02` (`HICHI_EPD_PLL_STOCK`). `gfx_demo/main/demo_screen.c` is plain C shared with the host renderer.
  - `host_test/` — host build of everything above (see Commands). `mock_bus.c` records panel-layer bus events. `fake_idf.c` plus `idf_stub/` run the real ESP32 layer and record pin-level CS/DC framing. Both trace formats are compared with the evidence JSON.
- `tools/epd-preview.html` — offline 1:1 preview/converter page. Its `<script id="epd-codec">` block is the frame codec, and `tools/test_epd_preview.mjs` extracts and tests it, so keep that block DOM-free.
- `docs/superpowers/` — designs in `specs/`, implementation plans with checked-off steps in `plans/`.

## Commands

Builds are done on Windows PowerShell with the installed Espressif tools (ESP-IDF v6.1, RISC-V GCC 15.2.0, esptool 5.3.1):

```powershell
. 'C:/Espressif/tools/Microsoft.v6.1.PowerShell_profile.ps1'
Set-Location prototype
idf.py --no-ccache -D HICHI_REGION_BENCHMARK=OFF build            # normal display app
idf.py --no-ccache -B build-region -D SDKCONFIG=sdkconfig.region -D HICHI_REGION_BENCHMARK=ON build   # benchmark
# prototype/station and the other apps (counter, gfx_demo, sensors, controller_id, frame_rate_test): cd in and `idf.py --no-ccache build`
```

Host tests (gcc, Python 3, Node; no ESP-IDF). This runs the panel/cache tests, the ESP32 layer on the fake IDF, the controller-ID and gfx tests, the `test_station_*` tests, the lunar-holiday generator test, the preview-codec tests and both trace-vs-evidence checks:

```sh
make -C prototype/host_test test
make -C prototype/host_test demo   # writes build/demo_screen.bin, build/test_pattern.bin for epd-preview.html
```

A single test binary can be run directly, e.g. `prototype/host_test/build/test_gfx`. Any change to command bytes, order or delays must keep `tools/check_epd_trace.py` passing against `reverse-engineering/display-init-sequence.json`. Intentional departures from stock (currently the 100 ms settle before deep sleep and the 75 Hz PLL byte) go in its `DEVIATIONS` list with a cited reason; never edit the evidence JSON to match new code. If the evidence itself changes, update the JSON first; the checker refuses unclassified `condition` strings.

Regenerate fonts (pinned Pillow/fontTools; local Noto Sans 2.015 files):

```sh
python3 -m venv .venv && .venv/bin/pip install -r tools/requirements-fonts.txt
.venv/bin/python tools/gen_fonts.py --font-dir /usr/share/fonts/noto
```

Python tools (from repo root):

```sh
python tools/verify_firmware.py evidence/private/firmware.bin --app evidence/private/hichi-app0.bin --html-dir evidence/private
python3 tools/check_schematic.py reverse-engineering/schematic.yaml
```

ESP-IDF is not installed in the WSL environment, so `idf.py` builds and hardware runs happen on Windows. The host tests are the only automated checks; hardware results are recorded in the READMEs.

## Working rules specific to this repo

- **Never flash, erase, write eFuses or OTA without explicit owner approval** for that run. Approved hardware updates have been app-only (preserve bootloader, partition table and NVS). Do not send unverified panel commands.
- Private artifacts (full dump, app image, recovered HTML, schematic photo, Ghidra projects, decompiler exports) live in `evidence/private/` and are gitignored along with `*.bin`, `*.elf`, `*.gpr`, `*.zip`, `reverse-engineering/decompiled/`. Never commit them or print embedded credentials/serials.
- Ghidra access is via a read-only MCP connection (or manual/headless Ghidra); never fabricate tool results. Cite runtime addresses (e.g. `0x420158e8`) and app-file offsets; don't confuse raw flash offsets with runtime addresses (memory map in `HANDOFF.md` §4).
- Label every claim's evidence class: direct binary evidence, seller schematic, owner report, inference, or hardware test. Keep "controller candidate" (HX8717, matched against GxEPD2 1.6.5 `GxEPD2_420c_GDEY0420F51` and Good Display's GDEY042F51 reference code) distinct from confirmed controller identity — silicon is still unverified. Register meanings, datasheet sources and open panel-care recommendations are in `reverse-engineering/PANEL-RESEARCH.md`; never redistribute the vendor PDFs (Himax marks its datasheet confidential).
- The button is on GPIO2 (hardware test 2026-12-01). Seller-schematic items still open: GPIO3 role, panel sleep current. See `SCHEMATIC-REVIEW.md` before relying on them.
