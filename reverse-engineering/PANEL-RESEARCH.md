# Panel and controller research

Date: 2026-11-30. This document decodes the recovered init sequence against public documentation and lists what the documentation implies for the driver. **No panel command bytes were changed because of it.**

## Sources

None of these PDFs are committed. The Himax datasheet is marked confidential by Himax, although Good Display publishes it, so do not redistribute it. Re-download from the links and compare hashes.

| ID | Document | Where | SHA-256 |
|---|---|---|---|
| HX | Himax HX8717-A datasheet, preliminary v01, 76 pages (`HX8717-A_DS_preliminary_v01_230417.pdf`) | Good Display, "IC Driver HX8717", [companyfile/1424](https://www.good-display.com/companyfile/1424.html) | `4f1f12654e00c3382b7bfe7e876061823e44a83186847020f1c22cb60ae0ac44` |
| JD | JADARD JD79668AA datasheet v1.0.4, 81 pages | Good Display, [companyfile/1544](https://www.good-display.com/companyfile/1544.html) | `9faa1b6d738439526ca90c054e3bff8f1f96542561f362ce58efae7e11fc90b8` |
| GDS | Good Display GDEY042F51 product specification rev 1.0, 2023-09-19 | [companyfile/1327](https://www.good-display.com/companyfile/1327.html), product page [506](https://www.good-display.com/product/506.html) | `adfa8528ffc94c62ddc3dad55bb13f4ac6d13dc35f4a18cb28e8a17a0763b602` |
| GDC | Good Display Arduino sample `A32-GDEY042F51-20230921.rar` | [companyfile/1326](https://www.good-display.com/companyfile/1326.html) | not recorded |
| GX | GxEPD2 1.6.5 `GxEPD2_420c_GDEY0420F51.h/.cpp` | [GitHub](https://github.com/ZinggJM/GxEPD2/blob/1.6.5/src/epd4c/GxEPD2_420c_GDEY0420F51.cpp) | git blob in `display-driver-findings.md` |

The GDS command-table pages (11–23) are images and were not read; register meanings below come from HX and JD.

## Identity: what is and is not established

- **Same init as the vendor reference.** The 15 register writes recovered from the stock firmware are byte-for-byte identical to GDC `EPD_init()`. They also match GX, which comments that its code is "based on Demo Example from Good Display". The stock firmware therefore drives the panel exactly as Good Display intends a GDEY042F51-class panel to be driven. *Evidence: binary + vendor sample.*
- **Controller.** GDS and the Good Display product page name the **HX8717 (Himax)**, and GX says "HX8717, no specs". JD79668 is a near-identical controller from another vendor. It has the same 400 × 300 2-bit SRAM, the same command numbers for almost all registers, the same voltage steps and the same check codes. Some sellers name it for other 4.2" four-colour panels. The two datasheets each document a different subset of the stock init: HX lacks 0x65 and 0xE0, while JD lacks 0x03. The recovered sequence cannot tell the two chips apart. On the owner's unit, `prototype/controller_id` read REV (0x70) as **`06 01 01`** in both read framings (*hardware test, 2026-11-30*). That is neither HX's documented `06 05 01` nor JD's `06 02 01`, although it has the same `06 xx 01` shape. The same run read LPD `01` (supply normal) and TSC `1e 00` (about 30 °C, consistent with the board NTC's provisional 30.6–31.2 °C in the sensor run), so the SDA read-back path works. *Status: HX8717 is the vendor-stated controller for GDEY042F51; the chip on the owner's panel is still unconfirmed. Its REV value is documented by neither datasheet and may be a customized field or a different revision.*
- **Panel.** The owner's ribbon reads HINK-E042A11-FPC-A0 (HINK is the Holitech e-paper prefix). No datasheet was found for it. Seller listings for "HINK-E042A11-A0" contradict each other: some say black/white/red, others black/white/yellow. The stock firmware drives four colours, and the owner saw black, white, yellow and red on this unit. GDEY042F51 is an equivalent-behaving reference, **not** a confirmed identical part.

## Init sequence decoded

Evidence for the meaning column: **HX** and **JD** = datasheet register description; **JD-MTP** = value equals the JD79668 factory-default byte at that position in its MTP default table (section 9.3); **inf** = inference.

| Cmd | Data | Register | Meaning | Source |
|---|---|---|---|---|
| 00 | 0F | PSR, first byte | RES=00 (400 × 300), PST_mode 0, UD=1 (scan up, G0 first), SHL=1 (shift right, S0 first), SHD_N=1 (booster on), RST_N=1 (no soft reset). Equals the chip default. | HX, JD |
| 00 | 09 | PSR, second byte | LUT_EN=0 (waveform from on-chip OTP), FOPT=0 (one GND frame after the waveform), VCMZ=0, TS_AUTO=1 (temperature sensor read once after reset), TIEG=0, NORG=0, VC_LUTZ=1 (VCOM floats after refresh). Equals the chip default. | HX, JD |
| 01 | 07 00 22 78 0A 22 | PWR | Internal DC/DC for VSPL, VSPH/VSN and VGH/VGL. VGH/VGL = ±20 V. VSPL(mode 0) = 6.4 V, VSPH = 15.0 V, VSN = −4.0 V, VSPL(mode 1) = 6.4 V. The encoding is 3.0 V + 0.1 V × code. GDC labels these bytes "RED", "WHITE", "RED". | HX, JD, GDC |
| 03 | 10 54 44 | POFS | Power-off: VGH/VGL off after 40 ms, source rails after 20 ms. 54/44 are the defaults of the discharge timing, which is unused because 0x02 is sent with EDSE=0. JD does not document 0x03 but its MTP defaults hold 54/44. | HX; JD-MTP |
| 06 | 26 26 26 | BTST | VGH booster soft start, phases A/B/C. HX decodes 0x26 as 10 ms soft start, drive strength 5 of 8, GDR minimum off time 3.34 µs. JD encodes BTST differently, so the decoding depends on the chip. | HX (JD differs) |
| 30 | 02 | PLL | 50 Hz frame rate, no dynamic rate. Default. | HX, JD |
| 41 | 00 | TSE | Internal temperature sensor enabled, offset +0 °C. Default. The OTP waveform is chosen by on-chip temperature. | HX, JD |
| 50 | 37 | CDI | VBD=001 with DDX=1 (border follows grey level 1, white), DDX=1 (data not inverted), CDI=0111 (10 Hsync VCOM-to-data interval). | HX, JD |
| 60 | 02 02 | not documented in HX or JD | Probably "TCON" (gate/source non-overlap), as in related UltraChip-style controllers. JD's MTP defaults hold reserved bytes `02 02` between the CDI and TRES entries. | inf; JD-MTP |
| 61 | 01 90 01 2C | TRES | 400 × 300. | HX, JD |
| 65 | 00 00 00 00 | GSST (JD only) | Source and gate start at 0. HX lists 0x65 as reserved. | JD |
| 82 | AD | VDCS | VCOM DC = −2.25 V (0x2D × −0.05 V). On HX, bit 7 = 1 selects the register value over the OTP value. | HX, JD |
| E7 | 1C | not documented | Equals JD's reserved MTP default byte (F83h = 1C). | inf; JD-MTP |
| E3 | 22 | PWS | Power saving during refresh: VCOM width 2 line periods, source width 2 × 500 ns. | HX, JD |
| E0 | 00 | CCSET (JD only) | Cascade off (single chip). HX lists 0xE0 as reserved. | JD |
| E9 | 01 | not documented | Unknown. | — |
| 04 | — | PON | Power on. BUSY_N goes high when the rails are ready. | HX, JD |

Runtime commands:

| Cmd | Data | Meaning | Source |
|---|---|---|---|
| 10 | 30,000 B | DTM: 2-bit pixels, four per byte, first pixel in bits 7:6. With DDX=1, codes 00/01/10/11 select grey levels 0–3. GDC defines them as **black 00, white 01, yellow 10, red 11**, matching the stock upload format and the owner's test photo. | HX, GDC, hardware test |
| 83 | 9 B | PTLW: inclusive window. Horizontal addresses are forced to multiples of 4 (start low bits 00, end low bits 11). The last byte is PMODE (1 = partial). **"Gates scan both inside and outside of the partial window."** | HX |
| 50 | 37 / 97 | Before refresh: 0x37 for full refresh (border white). 0x97 for partial refresh: VBD=100 with DDX=1 floats the border, which is also the chip default. | HX, GX |
| 12 | 00 | DRF: refresh with AC VCOM (follows the LUT). BUSY_N low until the refresh is done. | HX, JD |
| 02 | 00 | POF: power off without EPD discharge. BUSY_N low until the power-off sequence completes. Registers are kept. | HX, JD |
| 07 | A5 | DSLP: deep sleep. Executes only with check code A5. Leaving deep sleep needs a hardware reset. | HX, JD |

## Electrical and timing facts

| Item | Value | Source | Driver status |
|---|---|---|---|
| BUSY polarity | BUSY_N low = busy, high = ready | HX, JD | Matches (active low) |
| SPI clock | write cycle ≥ 100 ns (10 MHz max); GDC uses 10 MHz, mode 0, MSB first | HX, JD, GDC | 4 MHz, within spec |
| CS framing | "recommended to set CSB high every 8 bits" against noise | HX | Stock and GX hold CS low through the 30,000-byte stream; GDC pulses CS per byte. Stock behaviour kept; it works on this unit. |
| Reset | RST_N low ≥ 100 µs (HX); the JD deep-sleep exit figure shows RST_N > 1.5 ms. GDC holds it low 40 ms with 20/50 ms margins. | HX, JD, GDC | 2 ms low, which meets both |
| Supply | VCI 2.3–3.6 V (typ. 3.3 V) | GDS | Board 3.3 V |
| Refresh time | 28 s typical at 25 °C (GDS). GX measured about 27.7 s. | GDS, GX | Measured 21.0 s on the owner's unit; 50 s BUSY timeout |
| Refresh current / power | 8 mA typ. at 3.0 V; 26.4 mW typ. | GDS | — |
| Standby / deep sleep current | 27 µA typ. (34 max) / 1 µA typ. (5 max) | GDS | Not yet measured on the board |
| Operating temperature | 0–40 °C (storage −25–70 °C) | GDS | Not enforced |
| Resolution, pitch, active area | 400 × 300, 0.212 mm, 84.8 × 63.6 mm | GDS | The preview tool now uses 84.8 × 63.6 mm |
| Life | 1,000,000 refreshes or 5 years | GDS | — |

## Implications and recommendations

The owner approved items 1–4 on 2026-11-30. Items 1–3 are implemented in `prototype/components/hichi_display` and host-tested, and ran on the original unit the same day (`prototype/README.md`). Item 1 is confirmed by log timestamps. Item 2 worked within one clock run but missed a reset while the clock had never been set to real time. A clock run kept in RTC memory now fixes that, confirmed on hardware on 2026-12-01. Item 3 was not exercised, because no app passes a temperature yet. Item 4 is the separate read-only app [`prototype/controller_id`](../prototype/controller_id/README.md); its result is under *Identity* above.

1. **Delay before deep sleep (recommended).** GDC sends `02 00`, waits for BUSY, then waits **100 ms, commented "necessary, 100 ms at least"**, then sends `07 A5`. The stock firmware and GX send `07 A5` immediately after BUSY releases and wait 100 ms *afterwards*. Adding the delay before 0x07 costs 100 ms per update and adds no command. It would deliberately depart from the stock trace, so `display-init-sequence.json` and `check_epd_trace.py` would need an explicit "deviation" entry.
2. **Refresh at least every 24 hours.** GDS precaution 5 says ghosting or image sticking can occur if the panel is not refreshed every 24 h, and recommends storing or shipping with an all-white image. The frame-skip cache can currently keep an identical image indefinitely. Add a maximum age to the digest record, for example a forced full refresh once a day. The device already needs real time for the calendar.
3. **Temperature gate.** The panel is rated for 0–40 °C, and the waveform depends on the on-chip sensor. Skipping or deferring refreshes outside that range (from the board NTC) avoids poor updates and long BUSY times.
4. **Confirm the controller (optional, read-only).** Command 0x70 (REV) returns three bytes: HX documents `06 05 01`, JD documents `06 02 01`. Either value may be customized. The board has no MISO, but in 4-wire mode reads come back on SDA (GPIO5). This needs an ESP-IDF 3-wire half-duplex read and owner approval, because it sends an unrecorded command. **Done:** the bit-banged read returned `06 01 01`, matching neither documented value (see *Identity*).
5. **Partial refresh is not useful on this panel.** The partial window only limits which RAM is written; the gates still scan the whole panel. GX also marks the panel without fast partial update. This explains the measured 21 s region updates. Keep full refresh.
6. **Keep the stock register values.** The waveform lives in OTP and the init matches the vendor reference. Nothing in the datasheets suggests a better value for this panel. Never change VCOM (0x82), voltages (0x01) or the LUT source.
7. **Always end with deep sleep.** GDC warns that leaving the panel out of deep sleep "may result in a reduced lifespan". The driver already hibernates after every update and stops on a BUSY timeout. A timeout currently leaves the panel powered until the next boot or a reset. That keeps the stock policy of sending nothing to a stuck panel, and is worth revisiting with the owner.
