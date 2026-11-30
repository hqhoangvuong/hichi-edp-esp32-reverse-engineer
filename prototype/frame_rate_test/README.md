# Frame-rate experiment

This separate ESP-IDF 6.1 app measures how the PLL frame rate (command 0x30) changes the refresh time and the colours. The background is in [PANEL-RESEARCH.md](../../reverse-engineering/PANEL-RESEARCH.md), section *Faster refresh*: no vendor fast mode exists for this panel family, and the frame rate is the only documented lever.

## What it does

It draws a test image ([`main/test_screen.c`](main/test_screen.c)) and shows it three times through `hichi_display_frame_rate_test()`:

1. 65 Hz (PLL `0x03`)
2. 75 Hz (PLL `0x04`)
3. 50 Hz (PLL `0x02`, stock), which leaves a clean image

Each step is the full stock update (reset, init, white fill, frame, refresh, power off, settle, deep sleep, board off). Only the byte after 0x30 differs. The image has a large rate label, solid black/white/yellow/red fields, and fine Vietnamese text in red on white, yellow on black, and black and red on yellow. The label changes every step, so ghosting of the previous label shows. After steps 1 and 2 the app waits 90 s for a photograph. The serial log gives each refresh's BUSY time.

The frame record is invalidated, so the next normal display app refreshes.

## Build

```powershell
. 'C:/Espressif/tools/Microsoft.v6.1.PowerShell_profile.ps1'
Set-Location prototype/frame_rate_test
idf.py --no-ccache build
```

The image is `build/hichi_frame_rate_test.bin`.

## Running it

**Flashing needs owner approval** (AGENTS.md). Update only the app partition at 0x10000, then start it with esptool `--after watchdog-reset`. Afterwards, reflash the normal display app.

## Result on the original unit (2026-12-01)

| Step | PLL | BUSY during refresh | 50 Hz time × 50/rate |
|---|---|---|---|
| 1 | 65 Hz | 16,088 ms | 16.16 s |
| 2 | 75 Hz | 13,946 ms | 14.01 s |
| 3 | 50 Hz | 21,014 ms | — |

The refresh time scales with the frame period: the OTP waveform is about 1,050 frames long at every rate tested. The owner reports that the 75 Hz image looks the same as the 50 Hz image; 65 Hz was not reported separately. Limits are in `PANEL-RESEARCH.md`.

The second and third updates logged `gpio: conflict found for GPIO[3]`, `[6]`, `[7]` and `[10]`. `hichi_epd_esp32_open()` calls `gpio_config()` on every open, which reserves the output pins, and close does not release them. ESP-IDF 6.1 only warns (`esp_driver_gpio/src/gpio.c`), and the updates completed normally. **Fixed afterwards:** the driver now calls `gpio_config()` only on the first open of each boot. Releasing the pins on close is not an option: that needs `gpio_reset_pin()`, which enables the pull-up and would lift GPIO3. `fake_idf.c` now models the reservation, so a second `gpio_config()` on a reserved output pin fails the host tests. Confirmed on hardware on 2026-12-01 (owner-approved): a re-run with the fix logged no conflict warnings across its three updates, and the refresh times repeated within 2 ms (16,090 / 13,948 / 21,016 ms).
