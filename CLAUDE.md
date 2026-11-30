# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## What this repo is

Reverse engineering of the stock firmware of a "Hichi Smart Weather" ESP32-C3 device (4.2" 400×300 e-paper, four-color) plus ESP-IDF prototypes toward a replacement firmware. **`AGENTS.md` is the binding rule set** (safety, evidence, licensing) — read it first, then `HANDOFF.md` and the `reverse-engineering/*.md` docs it names.

`HANDOFF.md` §1 (milestone table) and §7 (next actions) track current project state; keep them updated when milestones change. Detailed hardware test outcomes are recorded in `prototype/README.md` and `prototype/sensors/README.md`.

## Layout

- `reverse-engineering/` — evidence-backed findings. `display-init-sequence.json` is the machine-readable command/data/delay sequence with `source` addresses and `confidence` per step; `function-map.md` maps Ghidra runtime addresses to roles. `schematic.yaml` is the single source of truth for the seller-schematic netlist (redraw SVG/PNG is derived from it).
- `tools/` — standard-library Python, read-only: `verify_firmware.py` (checks the private dump against the known SHA-256, partition MD5, app integrity) and `check_schematic.py` (validates `schematic.yaml`; needs PyYAML).
- `prototype/` — ESP-IDF 6.1 projects for ESP32-C3, 4 MiB flash:
  - `components/hichi_display/` — the reusable driver. Public API is `hichi_display_show(frame, 30000, &refreshed)`; frame is row-major, 2 bits/pixel, leftmost pixel in bits 7:6, indices black=0, white=1, yellow=2, red=3. It skips the refresh if the frame's SHA-256 matches the digest in NVS namespace `hichi_epd` (digest is invalidated before touching the panel, saved only after refresh + power-off + hibernate succeed). Sequence: init (15 HX8717-style command pairs) → white RAM fill → `0x83` window + `0x10` data → `0x50/0x12` refresh → `0x02` power off → `0x07 A5` hibernate. SPI2 at 4 MHz mode 0, pins SCK4 MOSI5 CS10 DC6 RST7 BUSY8 (active low, 50 s timeout); GPIO3 is driven high like stock but its board role is unverified.
  - `main/` — display test app (`display_test.c`), optional region benchmark behind the `HICHI_REGION_BENCHMARK` CMake option.
  - `counter/` and `sensors/` — separate IDF projects; `counter` pulls the driver via `EXTRA_COMPONENT_DIRS`, `sensors` is ADC + timer deep-sleep and does not touch display GPIOs or NVS.
- `docs/superpowers/plans/` — implementation plans with checked-off steps.

## Commands

Builds are done on Windows PowerShell with the installed Espressif tools (ESP-IDF v6.1, RISC-V GCC 15.2.0, esptool 5.3.1):

```powershell
. 'C:/Espressif/tools/Microsoft.v6.1.PowerShell_profile.ps1'
Set-Location prototype
idf.py --no-ccache -D HICHI_REGION_BENCHMARK=OFF build            # normal display app
idf.py --no-ccache -B build-region -D SDKCONFIG=sdkconfig.region -D HICHI_REGION_BENCHMARK=ON build   # benchmark
# prototype/counter and prototype/sensors: cd in and `idf.py --no-ccache build`
```

Python tools (from repo root):

```sh
python tools/verify_firmware.py evidence/private/firmware.bin --app evidence/private/hichi-app0.bin --html-dir evidence/private
python3 tools/check_schematic.py reverse-engineering/schematic.yaml
```

There is no automated test suite; validation is static evidence plus owner-approved hardware runs recorded in the READMEs.

## Working rules specific to this repo

- **Never flash, erase, write eFuses or OTA without explicit owner approval** for that run. Approved hardware updates have been app-only (preserve bootloader, partition table and NVS). Do not send unverified panel commands.
- Private artifacts (full dump, app image, recovered HTML, schematic photo, Ghidra projects, decompiler exports) live in `evidence/private/` and are gitignored along with `*.bin`, `*.elf`, `*.gpr`, `*.zip`, `reverse-engineering/decompiled/`. Never commit them or print embedded credentials/serials.
- Ghidra access is via a read-only MCP connection (or manual/headless Ghidra); never fabricate tool results. Cite runtime addresses (e.g. `0x420158e8`) and app-file offsets; don't confuse raw flash offsets with runtime addresses (memory map in `HANDOFF.md` §4).
- Label every claim's evidence class: direct binary evidence, seller schematic, owner report, inference, or hardware test. Keep "controller candidate" (HX8717, matched against GxEPD2 1.6.5 `GxEPD2_420c_GDEY0420F51`) distinct from confirmed controller identity — silicon is still unverified.
- Seller-schematic items still open: button on GPIO2 vs GPIO21, GPIO3 role, panel sleep current. See `SCHEMATIC-REVIEW.md` before relying on them.
