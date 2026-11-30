# Panel and controller research

Date: 2026-11-30. This document decodes the recovered init sequence against public documentation and lists what the documentation implies for the driver. **No panel command bytes were changed because of it.**

## Sources

None of these PDFs are committed. The Himax datasheet is marked confidential by Himax, although Good Display publishes it, so do not redistribute it. Re-download from the links and compare hashes.

| ID | Document | Where | SHA-256 |
|---|---|---|---|
| HX | Himax HX8717-A datasheet, preliminary v01, 76 pages (`HX8717-A_DS_preliminary_v01_230417.pdf`) | Good Display, "IC Driver HX8717", [companyfile/1424](https://www.good-display.com/companyfile/1424.html) | `4f1f12654e00c3382b7bfe7e876061823e44a83186847020f1c22cb60ae0ac44` |
| JD | JADARD JD79668AA datasheet v1.0.4, 81 pages | Good Display, [companyfile/1544](https://www.good-display.com/companyfile/1544.html) | `9faa1b6d738439526ca90c054e3bff8f1f96542561f362ce58efae7e11fc90b8` |
| GDS | Good Display GDEY042F51 product specification rev 1.0, 2023-09-19 | [companyfile/1327](https://www.good-display.com/companyfile/1327.html), product page [506](https://www.good-display.com/product/506.html) | `adfa8528ffc94c62ddc3dad55bb13f4ac6d13dc35f4a18cb28e8a17a0763b602` |
| GDC | Good Display Arduino sample `A32-GDEY042F51-20230921.rar` | [companyfile/1326](https://www.good-display.com/companyfile/1326.html) | `3f2bec7d80e684d2998601af7bcf1f086aa1cb125e19ced9ff60ff466c979087` |
| GX | GxEPD2 1.6.5 `GxEPD2_420c_GDEY0420F51.h/.cpp` | [GitHub](https://github.com/ZinggJM/GxEPD2/blob/1.6.5/src/epd4c/GxEPD2_420c_GDEY0420F51.cpp) | git blob in `display-driver-findings.md` |
| F52C | Good Display Arduino sample for GDEM042F52 (4.2" BWRY, "12s fast refresh", end of life), `A32-GDEM042F52-20240618.rar` (contains `A32-GDEM042F52-F-20250213`) | [companyfile/1541](https://www.good-display.com/companyfile/1541.html), product page [564](https://www.good-display.com/product/564.html) | `4c61976c7b75c4374a703fd22cf89ba19c9cdc81dfbf841d8cc8e4354d02e969` |
| F52S | Good Display GDEM042F52 specification (mostly images) | [companyfile/1548](https://www.good-display.com/companyfile/1548.html) | `eb423c83b8d025e24e6aac32f64d44100dfbfc582f3afa3671299a9d73bf23ee` |
| WSG | Waveshare 4.2" e-Paper (G) driver `EPD_4in2g.c` | [GitHub](https://github.com/waveshareteam/e-Paper/blob/master/E-paper_Separate_Program/4in2_e-Paper_G/RaspberryPi_JetsonNano/c/lib/e-Paper/EPD_4in2g.c), read 2026-12-01 | — |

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
| Refresh time | 28 s typical at 25 °C (GDS). GX measured about 27.7 s. | GDS, GX | Measured 21.0 s at stock 50 Hz and 13.9 s at the driver's default 75 Hz on the owner's unit; 50 s BUSY timeout |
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
5. **Partial refresh is not useful on this panel.** The partial window only limits which RAM is written; the gates still scan the whole panel. GX also marks the panel without fast partial update. This explains the measured 21 s region updates. At the 75 Hz default they took 13.9 s, the same as a full refresh, and the owner saw a thin ghosting border around the 40 × 40 test square afterwards, which one full refresh cleared (*hardware test + owner report*, 2026-12-01). Keep full refresh.
6. **Keep the stock register values.** The waveform lives in OTP and the init matches the vendor reference. Nothing in the datasheets suggests a better value for this panel. Never change VCOM (0x82), voltages (0x01) or the LUT source. The one exception is the PLL frame rate (0x30), 75 Hz by owner decision; see *Faster refresh*.
7. **Always end with deep sleep.** GDC warns that leaving the panel out of deep sleep "may result in a reduced lifespan". The driver already hibernates after every update and stops on a BUSY timeout. A timeout currently leaves the panel powered until the next boot or a reset. That keeps the stock policy of sending nothing to a stuck panel, and is worth revisiting with the owner.

## Faster refresh (research 2026-12-01)

Question: can a full refresh be made shorter than the 21 s measured on this unit? No source was sent to the panel for this; it is desk research only.

**Where the time goes.** On the owner's unit one update takes about 22.1 s from reset to deep sleep. About 21.0 s is BUSY during DRF (0x12), while the controller plays the waveform from OTP. Power-on, the two 30,000-byte streams at 4 MHz and power-off take about 0.5 s, and the post-sleep tail about 0.7 s (*hardware test*). Faster SPI would save about 70 ms, and partial refresh is no faster (item 5 above).

**No fast mode for this panel family.** GDC has only `EPD_init()`, and GX has no fast mode (`full_refresh_time = 30000`, `hasFastPartialUpdate = false`). Both write PLL as `0xf7 & 0x02`, which clears the dynamic-frame-rate bit (*vendor sample + GX*).

**The 12 s 4.2" four-colour panels are a different family.** F52C's normal `EPD_init()` shares almost nothing with the stock/GDC init: `4D 78`, `00 0F 29`, a 7-byte BTST, `30 08` (commented "frame go with waveform", that is the dynamic bit set) and `AE CF`, `B0 13`, `BD 07`, `BE FE`. WSG uses the same init for the Waveshare 4.2" (G). Its `EPD_init_Fast()` adds `E0 02`, `E6 5A` and `A5 00` (then waits for BUSY) after power-on, plus `B4 D0` and `B6 6F` (*vendor sample*). None of `4D`, `A5`, `AE`, `B0`, `B4`, `B6`, `BD`, `BE` or `E6` is in the HX or JD command lists; JD's `E0` is cascade-only and HX lists `E0` as reserved. The pattern looks like selecting a dedicated fast waveform in that panel's OTP by forcing a temperature value (*inference*). The owner's panel matches GDEY042F51 byte for byte instead, and its OTP content is undocumented ("OTP data/mapping address will be controlled by E Ink" in HX; "LUT Compress data" in JD's MTP map). Sending the F52 fast sequence would therefore be an unverified command to an unidentified controller (REV `06 01 01`), which AGENTS.md rules out.

**No custom waveform.** LUT_EN=1 selects "LUT from register", but neither HX nor JD documents any command to load LUT registers (*datasheets*).

**Documented knobs on this controller:**

| Knob | Documented range | Expected effect | Caveat |
|---|---|---|---|
| PLL 0x30, FR[2:0] | 12.5, 25, **50 (stock)**, 65, 75, 85, 100, 120 Hz; identical table in HX and JD | If the OTP waveform is a fixed number of frames, refresh time scales with 50/rate: 65 Hz ≈ 16 s, 75 Hz ≈ 14 s, 100 Hz ≈ 10.5 s (*inference*) | Every drive phase gets shorter, so red and yellow are likely to come out paler and ghosting to rise. Untested on any 4-colour panel we found. Voltages and the waveform's own balance are unchanged |
| TSE 0x41, TO[3:0] | HX: −8 to +7 °C in 1 °C steps; JD: −4 to +3.5 °C in 0.5 °C steps (+0.25 via TO[4]) | Shifts the temperature the controller uses to choose an OTP waveform; refresh time does depend on it (spec 28 s at 25 °C, measured 21 s with the on-chip sensor at about 30 °C) | The same byte means different offsets on the two candidate chips, and the OTP temperature ranges are unknown, so the effect is unpredictable. A waveform meant for a warmer panel under-drives a cooler one |

**Conclusion.** No vendor-supported way to shorten the refresh exists for this panel. The only documented lever is the frame rate, with an image-quality cost that has to be measured.

**Frame-rate experiment (*hardware test*, 2026-12-01, owner-approved).** [`prototype/frame_rate_test`](../prototype/frame_rate_test/README.md) showed the same test image at three rates. Only the 0x30 byte differed from the stock update:

| PLL | Refresh BUSY | 50 Hz time × 50/rate |
|---|---|---|
| `0x03`, 65 Hz | 16,088 ms | 16.16 s |
| `0x04`, 75 Hz | 13,946 ms | 14.01 s |
| `0x02`, 50 Hz | 21,014 ms | — |

The time scales with the frame period, which confirms the inference above: the OTP waveform is about 1,050 frames long at every tested rate. Power-on and power-off times were unchanged (108 ms; 154–160 ms). **Owner report:** the 75 Hz image looks the same as the 50 Hz image (*owner report*, visual comparison by eye, no instrument). 65 Hz was not reported separately. Limits: one unit, one refresh per rate, ambient about 30 °C (on-chip TSC). Behaviour at low temperature, where the waveform is longer and under-driving is more likely, and long-term effects are untested (*inference*). **Decision:** on 2026-12-01 the owner made 75 Hz (`0x04`) the driver default (`HICHI_EPD_PLL_DEFAULT`). It is the second documented deviation in `tools/check_epd_trace.py`; the evidence JSON keeps the stock `02`. The limits above still apply.
