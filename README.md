# Hichi Smart Weather: reverse engineering and replacement firmware

The Hichi Smart Weather is an ESP32-C3 device with a 4.2" 400×300 four-color e-paper panel. This repository holds the reverse engineering of its stock firmware and an ESP-IDF 6.1 replacement: a Vietnamese weather and calendar station.

Start with `HANDOFF.md` (hardware, memory map, milestones in §1, next actions in §7). `AGENTS.md` holds the rules for coding agents: safety, evidence classes and licensing.

## Current state (2026-12-09)

- **Display protocol:** recovered statically through a read-only Ghidra connection (direct binary evidence). The full init sequence matches the GxEPD2 HX8717-family driver; the controller silicon is not confirmed.
- **Display driver:** runs on the original unit (hardware test, app-only flashes with owner approval). It differs from stock in two documented ways: a 100 ms settle before deep sleep and a 75 Hz frame rate instead of 50 Hz.
- **Weather and calendar station** (`prototype/station`): calendar, time, Wi-Fi, Open-Meteo weather, SHT3x and DS3231 modules, and setup from a phone all ran on the original unit (hardware test; many checks were skipped by owner decision and stay unverified). The installed app is `518fc35`. The airport weather (METAR) is merged and host-tested but has not run on hardware.
- **Still open:** logic-analyzer capture of the stock firmware, panel datasheet, spare-hardware bring-up, sleep current, battery calibration, the GPIO3 role and the power-path issue S-01 in `reverse-engineering/SCHEMATIC-REVIEW.md`.

## Layout

| Path | Contents |
|---|---|
| `HANDOFF.md` | Acquisition history, hardware, memory map, toolchain, milestones and next actions |
| `AGENTS.md` | Rules for coding agents |
| `reverse-engineering/` | Evidence-backed findings. `EVIDENCE.md`: hashes, offsets and Ghidra anchors. `DISPLAY-DRIVER.md`: the first work package. `display-driver-findings.md`, `function-map.md`, `display-init-sequence.json`: the recovered panel protocol with addresses, timing and confidence. `PANEL-RESEARCH.md`: registers decoded from the datasheets and vendor code. `WEB-AND-APP.md`: the recovered web contract and image format. `schematic.yaml`, its redraw and `SCHEMATIC-REVIEW.md`: the seller schematic (not physically verified) |
| `prototype/components/` | `hichi_display`: layered e-paper driver. `hichi_gfx`: drawing and UTF-8 text with Vietnamese Noto Sans fonts. `hichi_station`: plain-C station logic (calendar and lunar holidays, forecast and METAR parsing, sensors, settings, setup page) |
| `prototype/station/` | The weather and calendar firmware |
| `prototype/` | Also the display test app (`main/`) and the `counter`, `gfx_demo`, `sensors`, `controller_id` and `frame_rate_test` apps |
| `prototype/host_test/` | Host build and tests of all the plain-C code and the ESP32 display layer |
| `tools/` | `verify_firmware.py`: checks the private dump. `check_schematic.py`: validates the netlist. `check_epd_trace.py`: compares the driver's trace with the evidence. `gen_fonts.py`, `gen_lunar_holidays.py`: generators. `epd-preview.html`: offline page that shows a 30,000-byte frame exactly as the panel receives it and converts images |
| `docs/superpowers/` | Designs (`specs/`) and implementation plans (`plans/`) |
| `evidence/private/` | Private artifacts; ignored by Git |

## Getting started

Host tests need gcc, Python 3 and Node.js, not ESP-IDF:

```sh
make -C prototype/host_test test
```

ESP-IDF builds, flashing and the hardware test records are in `prototype/README.md` (display driver and test apps), `prototype/station/README.md` (station) and `prototype/sensors/README.md`. Do not flash the original unit without the owner's approval for that run; approved updates are app-only.

## Private evidence

The original firmware, recovered HTML files and schematic photo are not bundled, to avoid redistributing potentially sensitive or proprietary material. Copy them into `evidence/private/`, which Git ignores, then verify them:

```sh
python tools/verify_firmware.py evidence/private/firmware.bin --app evidence/private/hichi-app0.bin --html-dir evidence/private
python3 tools/check_schematic.py reverse-engineering/schematic.yaml   # needs PyYAML
```
