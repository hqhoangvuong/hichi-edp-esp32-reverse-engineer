# Seller schematic: electrical review

Scope: the seller schematic `IMG_1228.jpeg`, as captured in [`schematic.yaml`](schematic.yaml) (rev A) and the [redraw](schematic-redraw.svg). Cross-checked against [HANDOFF.md](../HANDOFF.md), the [display findings](display-driver-findings.md) and the [sensor prototype](../prototype/sensors/README.md).

Evidence classes follow `AGENTS.md`: **seller schematic**, **binary**, **hardware test**, **owner report**, **inference**. No item below has been checked with a continuity test, and the drawing omits the regulator, USB, decoupling and any charger. Treat every "fix" as a recommendation for replacement firmware or a future board, not a statement about the stock PCB.

## Summary

Every signal the drawing shows agrees with the stock firmware: SPI pins, DC/RESET/BUSY/CS, GPIO3, and the two ADC inputs. The open items are about the power path, the button GPIO and what GPIO3 actually enables. The power path matters most for safety, because a hardware test suggests USB 5 V is present on the battery connector.

Severity: 🔴 safety · 🟠 affects firmware design · 🟡 verify / document

| ID | Sev | Finding | Evidence | Recommendation |
|---|---|---|---|---|
| S-01 | 🔴 | **USB 5 V appears to be present on P1 pin 2 (VBAT).** The drawing ties P1.2 straight to U1's "5V" input, with no diode, charger or protection shown. With USB connected, GPIO1 read 2546–2549 mV. Through the 10k/10k divider that is ≈5.1 V on VBAT. | Seller schematic; hardware test; inference (divider tolerance unverified) | **Don't connect a Li-ion cell to P1 until the power path is verified.** Measure P1.2 with USB in and nothing on P1. Inspect the PCB for a charger IC, diode or protection. If there is none, a cell on P1 would see USB 5 V directly. |
| S-02 | 🟠 | **The battery ADC clips whenever USB is connected.** At ~5.1 V, VBAT_SENSE ≈ 2.55 V, which is above the ~2.5 V input range at 12 dB attenuation. On a 1S cell (3.0–4.2 V) the reading would be 1.50–2.10 V, which is in range. | Hardware test; Espressif ADC docs | In firmware, treat a reading of about 2450 mV or more as "external power", not as a battery level. The sensor prototype already withholds the estimate in this case. |
| S-03 | 🟠 | **The battery divider drains continuously.** R1/R3 draw 210 µA at 4.2 V, about 144 mAh per month. That probably dominates the sleep budget. | Seller schematic; arithmetic | Firmware can't fix this. On a future board, use 100k/100k (about 14 mAh/month) plus 100 nF on GPIO1, or a switched divider. Count it in any sleep-current measurement (HANDOFF already notes this). |
| S-04 | 🟠 | **The button is drawn to GPIO2 but labelled "GPIO21".** Only GPIO0–5 can wake the ESP32-C3 from deep sleep, so a GPIO21 button couldn't. GPIO2 is a strapping pin: the 4.7k pull-up keeps it high at reset, but holding the button during reset will upset boot-mode selection. | Seller schematic; Espressif docs; hardware test | **Resolved 2026-12-01: the button is on GPIO2.** The `prototype/station` probe saw GPIO2 low while the owner pressed SW1 (5, 66, 57 and 54 of 600 samples per 30 s window, 0 in the five idle windows after) and GPIO21 never. GPIO2 can wake from deep sleep. Still document "don't hold the button during reset". Optional: 100 nF across SW1 for debounce. |
| S-05 | 🟡 | **GPIO3 "EN" is a dangling label on the drawing,** but the stock firmware drives it high at display setup and can lower it in the sleep path (`0x42007ce0`). It is probably an off-sheet enable, for example for the panel or other peripherals. | Seller schematic; binary; inference | Keep mirroring the stock behaviour (the prototype already does). Trace GPIO3 on the PCB and measure which rail switches. Record the result in `schematic.yaml`. |
| S-06 | 🟡 | **EPD BUSY is on GPIO8, a strapping pin.** BUSY is active-low according to the binary. If the panel holds BUSY low while GPIO9 is forced low, download mode can fail. Flashing via USB Serial/JTAG worked in the logged tests. | Binary; hardware test; Espressif docs | If manual download mode misbehaves, power-cycle the board and enter download mode while the panel is idle. Don't re-wire the reference unit. |
| S-07 | 🟡 | **The NTC reading saturates near 53 °C.** With the NTC as the upper leg, 0 °C ≈ 0.76 V, 25 °C ≈ 1.65 V, 50 °C ≈ 2.43 V (B = 3950 provisional), with a slope of about 37 mV/°C at 25 °C. The divider follows the 3V3 rail but the ADC has an internal reference, so a 1 % sag in 3V3 shifts the result by about 0.5 °C. The 30.6–31.2 °C reading with USB connected may include self-heating of the board. | Seller schematic; arithmetic; hardware test; inference | Use the HANDOFF formula with the *measured* 3V3. Average and calibrate readings, and read with the radio off. Calibrate against a reference thermometer and use the firmware's offset field. Add 100 nF on GPIO0 on any new board. |
| S-08 | 🟡 | **Supply and decoupling aren't drawn.** A full refresh holds BUSY for about 21 s, and Wi-Fi peaks are several hundred mA. | Hardware test (prototype logs); inference | If running on battery, measure 3V3 droop during refresh and Wi-Fi connect before deciding on low-battery cut-off thresholds. |
| S-09 | 🟡 | **Drawing hygiene.** The NTC and button had no reference designators (now TH1, SW1). Net suffixes "RES1/BUSY1/CS3" were dropped. Several wire crossings have no junction dot. P2 orientation is unconfirmed. | Seller schematic | Normalised in `schematic.yaml`. Confirm Q4 and Q6 there. |

## What is consistent

- The SPI wiring (SCK 4, MOSI 5, no MISO, CS 10, DC 6, RESET 7, BUSY 8) matches the stock driver constructor and SPI begin call at `0x420025ca`.
- GPIO0 and GPIO1 are ADC1 channels. The drawing avoids ADC2, which is unreliable on the C3.
- GPIO9 is left free for boot selection, and GPIO18/19 (USB) are not used.

## Firmware checklist from this review

1. Battery: if the reading is ≥ ~2450 mV, report "external power"; otherwise VBAT = 2 × the calibrated reading. Average 16–64 samples.
2. NTC: use the measured 3V3, check for out-of-range or saturated readings, and apply the user offset.
3. Button: don't enable deep-sleep wake on any pin until Q1 is resolved. If GPIO2 is confirmed, use active-low wake.
4. GPIO3: keep the stock sequence (high at display setup, low in the sleep path) until Q2 is resolved.

## Numbers used

| Item | Value |
|---|---|
| ESP32-C3 ADC range at 12 dB attenuation | ~0–2.5 V, 12-bit |
| VBAT_SENSE at 3.0 / 3.7 / 4.2 / 5.1 V | 1.50 / 1.85 / 2.10 / 2.55 V |
| R1/R3 current at 4.2 V | 210 µA (≈144 mAh per 30 days at 4.0 V) |
| TEMP_SENSE at 0 / 25 / 50 / 53 °C | 0.76 / 1.65 / 2.43 / 2.50 V (B = 3950, R25 = 100k, 3.3 V) |
| NTC divider current at 25 °C | 16.5 µA |
| SW1 pressed current | 0.70 mA |
