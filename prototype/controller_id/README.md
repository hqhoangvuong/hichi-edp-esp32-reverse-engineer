# Controller identification (read-only)

This separate ESP-IDF 6.1 app tries to find out which controller chip drives the Hichi panel: Himax HX8717-A, the chip Good Display names for its GDEY042F51, or the near-identical JADARD JD79668AA. The reasoning is in [PANEL-RESEARCH.md](../../reverse-engineering/PANEL-RESEARCH.md).

## What it does

1. Drives GPIO3 high and waits 100 ms. It then applies the stock reset pulses (high 10 / low 2 / high 10 ms, then 20 / 2 / 2 ms) and waits up to 2 s for BUSY to go high. If BUSY stays low, it stops without sending any command.
2. Reads three registers. It writes no configuration and sends no power-on or refresh, so the panel's high-voltage rails stay off:
   - `0x70` REV, 3 bytes. The HX8717-A datasheet documents `06 05 01`; the JD79668AA datasheet documents `06 02 01`. Both say the field may be customized, so a different value is inconclusive, not proof of another chip.
   - `0x51` LPD, 1 byte. Bit 0 = 1 means the supply is normal; 0 means below about 2.5 V.
   - `0x40` TSC, 2 bytes. On-chip temperature; the first byte is in signed °C.
3. Sends deep sleep (`0x07 0xA5`), as the stock sleep path does, waits 100 ms, drives GPIO3 low and waits 500 ms.

The board has no MISO line. In 4-wire mode the controller answers on SDA, which is the MOSI pin (GPIO5). The app therefore bit-bangs SPI mode 0 at about 100 kHz. That is far below the 4 MHz read limit in both datasheets. GPIO5 becomes an input only while CS is low with DC high for a read, and is driven again after CS rises. The SPI peripheral is not used.

The datasheets show two read framings, so the app tries both and logs each result:

- **separate**: the command in one CS frame, then the data in a second CS frame with DC high. This matches the HX8717 text "MSB output after the CSB falling edge if DC is high".
- **single**: the command, then DC high and the data in the same CS frame.

A framing that the chip does not support reads `ff ff ff` or `00 00 00` and is reported as "no answer".

## Build

```powershell
. 'C:/Espressif/tools/Microsoft.v6.1.PowerShell_profile.ps1'
Set-Location prototype/controller_id
idf.py --no-ccache build
```

The image is `build/hichi_controller_id.bin`.

## Running it

**Flashing needs owner approval** (AGENTS.md). Update only the app partition, which keeps the bootloader, partition table and NVS. Afterwards, reflash the normal display app.

Expected log lines:

```
I controller_id: REV 0x70 (separate)      06 05 01
I controller_id:   separate framing: matches the HX8717-A datasheet default (06 05 01)
```

Record both REV lines, the LPD byte and the temperature in [PANEL-RESEARCH.md](../../reverse-engineering/PANEL-RESEARCH.md). If both framings say "no answer", the read path is not confirmed. It may need a logic-analyzer capture, or the panel may not drive SDA. That does not mean the panel is faulty. The panel is not refreshed, so the screen keeps its current image.

## Host test

`make -C prototype/host_test test` runs this program against a pin-level model of the controller (`host_test/test_controller_id.c`). The model answers in one framing at a time. The test checks bit order, framing, decoding, that the host never drives SDA while the controller does, and the deep-sleep tail. The model is built from the datasheets and has not been verified against the real chip.
