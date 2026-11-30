# Hichi Smart Weather — hand-off package

Extract into your private project directory. Start with `HANDOFF.md`, then give your coding agent `AGENTS.md` and ask it to complete the display-driver task.

- `HANDOFF.md`: acquisition history, hardware, memory map, toolchain and phased development plan.
- `AGENTS.md`: scoped instructions for Codex or another AI coding agent.
- `reverse-engineering/EVIDENCE.md`: reproducible binary evidence, hashes and Ghidra search anchors.
- `reverse-engineering/DISPLAY-DRIVER.md`: first technical work package, capture procedure, expected outputs and test gate.
- `reverse-engineering/WEB-AND-APP.md`: recovered client-side contract, image format and observed behavior.
- `tools/verify_firmware.py`: read-only verification script, Python standard library only.
- `reverse-engineering/schematic.yaml`: machine-readable netlist traced from the seller schematic, with evidence classes and open questions. Validate with `python3 tools/check_schematic.py reverse-engineering/schematic.yaml` (needs PyYAML).
- `reverse-engineering/schematic-redraw.svg` / `.png`: clean redraw of the seller schematic (not physically verified).
- `reverse-engineering/SCHEMATIC-REVIEW.md`: electrical review of the seller schematic and firmware implications.

The original firmware and recovered HTML files are not bundled to avoid duplicating potentially sensitive/proprietary material. Copy your existing artifacts privately into `evidence/private/`. The optional schematic can also be copied there. Do not commit this directory or raw reverse-engineering artifacts.

```sh
python tools/verify_firmware.py evidence/private/firmware.bin --app evidence/private/hichi-app0.bin --html-dir evidence/private
```

The project currently has no replacement firmware code. Ghidra import is working according to the owner; actual MCP setup and display protocol analysis remain pending.
