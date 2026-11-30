# Stock e-paper driver findings

## Evidence and program identity

The read-only Ghidra MCP connection opened one active program, `firmware.bin`. Ghidra reported an ELF-format import and little-endian RISC-V RV32IMC. All seven application block starts and lengths matched the verified local flash dump. Entry `FUN_ram_403807e4` appeared in the entry list and disassembled to a valid RISC-V prologue and control flow. Ghidra listed 9,779 functions and returned string XREFs and decompilations. The project-wide auto-analysis completion flag was unavailable through the queried interface. The project copy status was not established, so the session used the open program solely for read-only queries.

`python tools/verify_firmware.py firmware.bin` passed the reference flash hash, partition MD5 and embedded application integrity checks. Ghidra bytes matched local flash at the app entry (32 bytes at flash `0x4d7d8`), display vtable (80 bytes at `0x2fa0c`) and palette table (8 bytes at `0x2df6c`). The import's recorded source path was absent and MCP did not expose a whole-image hash. The map, byte samples and application-specific XREFs corroborate the import identity. See [evidence ledger](EVIDENCE.md) and [function map](function-map.md).

## GPIO, SPI and reset

| Signal | GPIO | Evidence |
|---|---:|---|
| SCK | 4 | Explicit SPI begin at `0x420025ca` |
| MOSI | 5 | Explicit SPI begin |
| MISO | none | SPI argument −1 |
| CS | 10 | Constructor and SPI SS argument. Driver toggles CS in software. |
| DC | 6 | Constructor and command helper |
| RESET | 7 | Constructor and reset helpers |
| BUSY | 8 | Constructor a4 in disassembly. Active low. |
| Board enable candidate | 3 | Driven high on first display setup, followed by a 100 ms delay. Sleep path can drive it low. Circuit role is unresolved. |

The display object sets SPI to **4 MHz, mode 0, MSB first**. The constructor stores frequency 4,000,000 and packed settings `0x0001`. The SPI transaction routine passes mode 0 and order 1 to hardware configuration. The pinned upstream base class independently matches those settings. Commands pulse CS with DC low and then restore DC high. Individual configuration data bytes pulse CS separately. A framebuffer stream holds CS low with DC high until the entire data window is sent. [GxEPD2 base driver](https://github.com/ZinggJM/GxEPD2/blob/1.6.5/src/GxEPD2_EPD.cpp)

- **Base setup** at `0x420025ca` passes initial=true, reset duration 2 ms, pulldown=false. Base reset at `0x42015258` drives RESET high 10 ms, low 2 ms, then high 10 ms before SPI and GPIO setup finish. The base routine supports an alternate low-then-input release branch controlled by its pulldown parameter.
- **Panel register init** at `0x420158e8` resets again if RESET is configured and either the initial-write or hibernation flag is set. RESET is driven high 20 ms, low 2 ms, and high 2 ms, then BUSY is polled. The routine clears the hibernation and powered flags after that reset.
- **BUSY** at `0x420153fe` waits 1 ms before sampling, returns when GPIO8 becomes high, and otherwise delays 1 ms per iteration or invokes a configured callback, rechecks, then checks elapsed time. The constructor supplies 50,000,000 µs and the loop exits after elapsed time exceeds that value. Timeout logs and returns through the ordinary exit path with no error result to the caller. The 100 ms or 30,000 ms parameters are fallback delays for an unconfigured BUSY pin. Nominal delays are software arguments. Actual wire timings remain to be measured. [Arduino-ESP32 3.3.2 time wrappers](https://github.com/espressif/arduino-esp32/blob/3.3.2/cores/esp32/esp32-hal-misc.c)

## Ordered protocol and controller comparison

The [sequence JSON](display-init-sequence.json) records the command/data split and branch conditions. Static ordering is reset as applicable → 15 initialization pairs → power on with `04` and BUSY wait if the power flag was clear → initial white RAM fill when requested → window and image data → refresh → power off. Each init command and its arguments match the pinned GxEPD2 `GxEPD2_420c_GDEY0420F51` driver. The comparison expanded resolution constants and verified all **15 commands and 32 data bytes** in order. Conditional reset, the `83` window layout, `10` data format, `50/12` refresh, `02` power off and `07` hibernate also match. The pinned driver object was fetched as Git blob `69595b05ae025009be1bf15fa2a0275c31eff43a`. [GxEPD2 1.6.5 panel driver](https://github.com/ZinggJM/GxEPD2/blob/1.6.5/src/epd4c/GxEPD2_420c_GDEY0420F51.cpp)

The upstream driver identifies its panel as GDEY0420F51 with HX8717. This is a strong firmware driver-family identification. The observed packed `10` stream and `50/12` refresh differ from the SSD1683-style `24/26` planes and `22/20` update. The UC8176-style family shares some opcodes, including `10` and `12`, but its two-plane convention does not account for the observed single packed stream or the full HX8717 register match. The stock ribbon marking comes from the owner. Exact controller silicon, panel equivalence, and safe interchangeable hardware remain unverified. The recovered init routine emits no separate host-supplied LUT payload. [GxEPD2 panel list](https://github.com/ZinggJM/GxEPD2/blob/1.6.5/README.md)

The [panel and controller research](PANEL-RESEARCH.md) adds more evidence. The same 15 writes appear byte for byte in Good Display's GDEY042F51 reference code. Good Display names the HX8717 (Himax) as that panel's controller. The research also decodes each register from the HX8717-A and JD79668AA datasheets. Three registers (0x60, 0xE7, 0xE9) are undocumented in both. The chip on the owner's HINK-E042A11 panel remains unconfirmed.

## Pixel format and refresh paths

The photo renderer `0x42003482` checks for 30,000 bytes, reads up to 300 rows of 100 bytes and sets rotation 0. The row decoder maps indices to RGB565 values `0000 FFFF FFE0 F800` from `0x3c11df6c`. The pixel writer maps these back to indices 0–3. The packed buffer begins at display object offset `0x6c`. The normal full-frame path passes invert=false and mirror_y=false and streams the bytes in row-major order under `10`. Each byte holds four pixels, leftmost in bits 7:6. Uniform black, white, yellow and red indices yield `00`, `55`, `AA` and `FF` bytes respectively. Native transport of index 2 is confirmed. The owner observed red, white, black and yellow on the installed stock screen, confirming all four colors are visible on that unit. The owner uploaded the [400 × 300 test pattern](display-test-pattern.png) through the stock interface. The [result photo](display-test-pattern-result.jpg) shows black top-left with an upright white L, white top-right, yellow bottom-left and red bottom-right. This confirms the expected palette mapping and orientation for the stock upload-to-display path on this unit. A short file read breaks the row loop after the buffer has been cleared to white. The 1-bit bitmap routine at `0x42015b94` separately expands each bit into a 0 or 1 palette index.

- `83` takes inclusive X start/end, Y start/end, each big-endian, then a mode flag. The full frame window uses `00 00 01 8F 00 00 01 2B 01`. Native writes align X to a four-pixel boundary and clip against 400×300. Full refresh re-emits the window.
- Refresh `0x42015640` writes `50 37` for a full update or `50 97` for a partial update, then `12 00`, delays 1 ms, waits for BUSY, and clears the register-initialized flag. The rectangle wrapper clips its region, aligns X and width, and chooses full mode for a full-screen rectangle.
- The normal full-page renderer powers off after refresh. If powered, `0x42015876` writes `02 00` and waits for BUSY. The sleep path `0x42007ce0` explicitly calls hibernate, which runs power-off first and sends `07 A5` if RESET is configured. It marks the panel hibernating and clears the initialized flag. The application then delays 100 ms, conditionally lowers GPIO3, and delays 500 ms. Register initialization on the next write uses the conditional reset above.

## Validation and bring-up gate

Static validation passed the image integrity, map, sampled bytes and upstream initialization checks. The stock upload test passed by visual comparison. No logic-analyzer capture or spare-hardware bring-up was performed. Capture stock cold start, ordinary full refresh, and sleep with passive 3.3 V-compatible probes on RESET, BUSY, SCK, MOSI, CS and DC. Use at least 24 MHz sampling for the nominal 4 MHz clock. Compare CS framing, RESET pulse widths, BUSY transitions, first fill, the window header, the 30,000-byte transfer and sleep ordering. A known asymmetric stock-upload pattern with separated black, white, red and yellow-index regions can resolve physical orientation and visible palette response.

Obtain the panel or module documentation that maps the owner-reported ribbon to a controller and supported power and refresh parameters. Once the sequence and safety of the physical variant are established, obtain owner approval before bringing up an equivalent spare. Test one full frame with bounded BUSY waits and verify sleep before testing repeated refreshes. The display bring-up gate remains open. See [display task and test gate](DISPLAY-DRIVER.md).
