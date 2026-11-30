# First engineering task — recover the display driver

## Known facts and boundaries

Owner-reported ribbon: HINK-E042A11-FPC-A0 4.2-inch B/W/R. Firmware uploader is 400 × 300 and uses black/white/yellow/red packed indices. GPIO wiring is in HANDOFF.md. Exact controller, native framebuffer organization, bit polarity, voltage/waveform requirements, RESET timings, BUSY polarity, SPI mode and frequency are unknown. Do not assume GxEPD2 compatibility, or that the web uploader format is the controller format.

## Static analysis workflow

1. Verify mapped segments, RISC-V little endian RV32IMC and entry 0x403807E4. Save an analyzed Ghidra project copy. Confirm MCP has a read-only method for function listing, decompile, XREFs and memory reads. If it does not, use GUI or headless tools. No MCP-specific function names are assumed.
2. Start with app-specific rendering and image-handler strings in EVIDENCE.md. Examine XREFs to `SMART WEATHER`, `INSIDE NTC100`, `HICHI SYSTEM`, `/upload_img`, and `LICH AM DUONG`. Find application initialization and rendering routines, then trace calls down to the display primitives. Try XREFs to known SDK/ROM symbols and search for immediate GPIO constants with corroborating call signatures. Constants alone do not identify functions.
3. Match Arduino/ESP-IDF GPIO, SPI and timing primitives with same-version source, known signatures and call behavior. Follow RISC-V AUIPC/ADDI address materialization if Ghidra missed data references. Identify C++ wrappers and indirect calls. Do not rename a function based on one weak clue.
4. Locate display command/data helpers. Inspect DC, CS, RESET and BUSY GPIO writes/reads (6,10,7,8), transaction boundaries, DMA/buffer operations and delays. Recover function signatures, address ranges, caller relationships, data direction and bit order. Determine whether the implementation uses hardware SPI or software bit-banging.
5. Trace the complete initialization, including hardware reset and all commands, arguments, delays and conditional BUSY waits. Include any LUT/waveform data or temperature-dependent paths; record evidence without changing values. Extract byte arrays only when needed and authorized.
6. Trace image conversion from the upload format into transfer buffers. Determine whether the driver uses separate bitplanes or direct packed data; verify byte count, ordering, orientation, bit polarity, yellow-index handling, and whether image data is mirrored or rotated.
7. Trace refresh, power-on/off, deep sleep/hibernate, timeout/error paths and wake reinitialization. Recover cadence and integration points later; focus on safe full refresh first.
8. Compare with reliable datasheets or version-pinned driver source. SSD1683-style examples often use 0x24/0x26 RAM write and 0x22/0x20 update; UC8176-style examples often use 0x10/0x13 data and 0x12 refresh. These are illustrative family fingerprints, not recovered commands. They are not sufficient to identify an exact panel. Check full initialization and power/waveform parameters, variant and BUSY polarity. Record conflicting evidence.

## Optional independent validation with logic analyzer

Capture the original stock device, powered normally, with high-impedance 3.3 V-compatible probes and common ground. Do not connect the analyzer's power output or drive the display signals. Confirm P2 orientation before probing. CH0=SCK P2-6, CH1=MOSI P2-5, CH2=CS P2-1, CH3=DC P2-4, CH4=RESET P2-3, CH5=BUSY P2-2, GND=P2-7. Start with 24 MHz sampling if sufficient for measured SPI speed; prefer several samples per clock period (4–10+ where practical), use a faster analyzer if needed. Measure SPI polarity/phase, bit order and CS polarity; mode 0/MSB-first/active-low is only a decoder starting point.

Capture cold startup, weather refresh, custom image refresh and sleep. Use triggering or longer segmented recordings to cover the full e-paper refresh, which may last many seconds. Export raw `.sr` and decoded transactions with timestamps and DC state. Preserve BUSY and RESET timing. Record the screen state and input stimulus. Capture known all-white/black/red and asymmetric uploaded patterns if normal stock controls allow; do not alter stock firmware or send undocumented commands. Store private captures locally.

## Deliverables and format

Create `function-map.md` with columns: address, original label, proposed label, signature, callers/callees, evidence, confidence. Create `display-driver-findings.md` with SPI setup, reset timing, BUSY behavior, controller comparison, framebuffer format, init/refresh/sleep and unknowns. Create `display-init-sequence.json` only as actual evidence is found. Suggested schema (illustrative, no actual opcode or timing inferred):

```json
{
  "status": "unverified",
  "controller": null,
  "spi": {"frequency_hz": null, "mode": null, "bit_order": null},
  "busy_active_level": null,
  "sequences": {"reset": [], "init": [], "refresh": [], "sleep": []},
  "unknowns": ["All sequences pending disassembly or capture"]
}
```

Each actual sequence element should contain type (`command`, `data`, `delay_ms`, `gpio`, `wait_busy`, `buffer_write`), relevant value(s), condition if applicable, source function address or capture timestamp, and confidence. Use null for unknowns. Preserve order and link data to its command. Document timing units and capture settings. Do not use illustrative commands as observed evidence.

## Test gate

Before flashing anything, review recovered sequence against the panel variant and confirm safe power/refresh/sleep behavior. With owner approval, use equivalent spare hardware for a minimal display-only firmware; if no spare exists, agree on recovery plan first. Validate reset/BUSY with bounded timeouts, white/black/red test regions, asymmetric orientation, repeated refresh at conservative panel-supported intervals, and sleep. Compare with the original device. Never test speculative VCOM or waveform parameters. If identity remains uncertain, request a capture or datasheet instead of guessing.
