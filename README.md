# Hichi Smart Weather — hand-off package

Extract into your private project directory. Start with `HANDOFF.md`, then give your coding agent `AGENTS.md` and ask it to complete the display-driver task.

- `HANDOFF.md`: acquisition history, hardware, memory map, toolchain and phased development plan.
- `AGENTS.md`: scoped instructions for Codex or another AI coding agent.
- `reverse-engineering/EVIDENCE.md`: reproducible binary evidence, hashes and Ghidra search anchors.
- `reverse-engineering/DISPLAY-DRIVER.md`: first technical work package, capture procedure, expected outputs and test gate.
- `reverse-engineering/display-driver-findings.md`, `function-map.md`, `display-init-sequence.json`: recovered stock e-paper protocol with Ghidra addresses, ordering, timing and confidence.
- `reverse-engineering/PANEL-RESEARCH.md`: init registers decoded from the HX8717/JD79668 datasheets and Good Display reference code; panel limits and driver recommendations.
- `prototype/`: ESP-IDF 6.1 projects for the ESP32-C3. It contains the layered `hichi_display` driver, the `hichi_gfx` drawing and Vietnamese font library, the display test, counter, graphics demo, sensor and read-only controller-identification apps, and the `host_test/` suite (`make -C prototype/host_test test`). Build instructions and hardware test records are in `prototype/README.md` and `prototype/sensors/README.md`.
- `tools/epd-preview.html`: offline page showing a 30,000-byte frame or a converted image exactly as the panel receives it, at 1:1, zoomed or real size.
- `docs/superpowers/plans/`: implementation plans with completed steps.
- `reverse-engineering/WEB-AND-APP.md`: recovered client-side contract, image format and observed behavior.
- `tools/verify_firmware.py`: read-only verification script, Python standard library only.
- `reverse-engineering/schematic.yaml`: machine-readable netlist traced from the seller schematic, with evidence classes and open questions. Validate with `python3 tools/check_schematic.py reverse-engineering/schematic.yaml` (needs PyYAML).
- `reverse-engineering/schematic-redraw.svg` / `.png`: clean redraw of the seller schematic (not physically verified).
- `reverse-engineering/SCHEMATIC-REVIEW.md`: electrical review of the seller schematic and firmware implications.

The original firmware and recovered HTML files are not bundled to avoid duplicating potentially sensitive/proprietary material. Copy your existing artifacts privately into `evidence/private/`. The optional schematic can also be copied there. Do not commit this directory or raw reverse-engineering artifacts.

```sh
python tools/verify_firmware.py evidence/private/firmware.bin --app evidence/private/hichi-app0.bin --html-dir evidence/private
```

## Current state (2026-11-30)

The stock display protocol has been recovered statically through a read-only Ghidra MCP connection. The full init sequence matches the GxEPD2 HX8717-family driver; the exact controller silicon is not confirmed. The ESP-IDF prototype driver has run on the original unit with owner approval (app-only flash): four-color test pattern and orientation confirmed by the owner, ~21 s full refresh, power-off and hibernate sent, and unchanged frames skip the refresh. Still open: logic-analyzer capture, panel datasheet, spare-hardware bring-up, sleep current, sensor calibration, button GPIO and the power-path issue in `SCHEMATIC-REVIEW.md`. See `HANDOFF.md` §1 and §7.
