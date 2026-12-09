# Weather and calendar firmware: design

Date: 2026-12-01. Status: draft for owner review.

**Amendment, 2026-12-02 (owner report):** the added sensor is an SHT3x (Sensirion), not an AHT20. Read "SHT3x" for "AHT20" below; addresses are 0x44 or 0x45 instead of 0x38.

## 1. Intent

The owner wants new firmware for the Hichi (ESP32-C3 with a 4.2" 400 × 300 four-colour e-paper panel). It should turn the device into a battery-powered wall or desk calendar and weather station that is better than the stock firmware:

- sharper and clearer graphics, with a more modern interface, in English for now;
- better indoor measurements from an added AHT20 temperature and humidity sensor;
- an added DS3231 real-time clock, so the date is always right;
- long battery life on a 3.7 V 1000 mAh LiPo.

The calendar is a normal month calendar. It marks Vietnamese holidays and the birthdays of a few people. It does **not** show lunar dates.

## 2. Goals, non-goals, anti-goals

**Goals**

1. One screen (layout A, section 5.1) showing the current weather, the indoor temperature and humidity, and the current month with holidays and birthdays.
2. Update once an hour on the hour during active hours, and not at all at night.
3. At least 2–3 months per charge on a 1000 mAh LiPo (owner's target). The estimate in section 5.8 is about 3–4 months.
4. Set up from a phone: Wi-Fi, location, active hours, holidays to show, and birthdays.
5. Keep showing a correct date and an honest screen when Wi-Fi or the weather service fails.

**Non-goals (first version)**

- Lunar dates on screen. Lunar *calculation* is still needed to place lunar holidays (section 5.5).
- Photo mode, image upload and the stock multi-mode cycling.
- Over-the-air firmware updates. Flash over USB, app-only, with owner approval (section 4).
- A Vietnamese interface. Keep all user-visible strings in one table so it can be added later; the fonts already cover Vietnamese.
- Faster refresh. At one update an hour the 75 Hz full refresh (about 14 s) is acceptable, so there are no new panel experiments.
- Home Assistant, MQTT, multiple pages, calendar sync from online services.

**Anti-goals (a failure even if everything else works)**

- The calendar shows the wrong date or the wrong "today".
- Old weather looks current. A flat battery must not leave a normal-looking screen behind.
- The LiPo is overcharged, over-discharged or exposed to USB 5 V.
- The original unit is bricked, or the bootloader, partition table or the stock NVS data are lost.
- Any panel command outside the verified driver sequence is sent.
- Wi-Fi passwords appear in logs, on screen or in the repository.

## 3. Current state this builds on

- `prototype/components/hichi_display`: driver run on the original unit (owner-approved, app-only). Full refresh about 14 s at the 75 Hz default. It skips an unchanged frame (SHA-256 record in NVS namespace `hichi_epd`), refreshes at least every 24 h, defers outside 0–40 °C when given a temperature, and hibernates the panel afterwards. API: `hichi_display_update(frame, size, &options, &outcome)`.
- `prototype/components/hichi_gfx`: plain-C drawing and UTF-8 text on the same 2 bit/pixel frame; fonts are generated from Noto Sans (OFL) by `tools/gen_fonts.py`.
- `prototype/host_test`: host builds of the driver and graphics, plus `render_demo` that writes frames for `tools/epd-preview.html`. The gfx_demo screen was confirmed by the owner to match the preview.
- `prototype/sensors`: ADC and timer-wake prototype; deep sleep and timer wake work on the unit.
- Partition table (verified from the dump): `app0` and `app1` are 0x1E0000 (1.875 MiB) each, `nvs` 0x5000, a 128 KiB LittleFS `spiffs` partition. The new app must fit `app0` so the partition table stays unchanged.

## 4. Constraints

**Safety and repository rules** (`AGENTS.md`, `CLAUDE.md`)

- Never flash, erase, write eFuses or OTA without explicit owner approval for that run. Hardware updates are app-only: keep the bootloader, partition table and NVS.
- No panel commands beyond the existing driver. Use `hichi_display_update()` unchanged; any change to command bytes, order or delays must keep `tools/check_epd_trace.py` passing.
- No flash encryption or other eFuse changes, so NVS is stored in plain text. Never read, log or reuse the stock firmware's NVS keys or embedded credentials; use a new namespace.
- No stock assets (HTML, icons, API key). New code, fonts and icons must be appropriately licensed. The public Vietnamese lunar-calendar code by Ho Ngoc Duc is licensed for non-commercial use only, so do not copy it; see section 5.5.
- Label evidence (hardware test, owner report, inference) when results are recorded in the READMEs and `HANDOFF.md`.

**Hardware facts and open items** (`HANDOFF.md` §3, `reverse-engineering/SCHEMATIC-REVIEW.md`)

- Used pins: GPIO0 NTC, GPIO1 battery divider, GPIO2 button (drawn; GPIO21 also written beside it, unverified), GPIO3 "EN" (role unknown, the driver mirrors stock), GPIO4–8 and GPIO10 panel. GPIO9 is a strapping pin. GPIO18/19 are native USB.
- Only GPIO0–5 can wake the ESP32-C3 from deep sleep.
- **S-01:** USB 5 V appears on battery connector P1 (about 5.1 V measured through the divider with USB in). The drawing shows no charger or protection. **Do not connect a LiPo to P1 until the power path is measured and a charger with protection is fitted.**
- **S-03:** the 10k/10k battery divider draws about 185–210 µA all the time.
- **S-02:** with USB present, the battery ADC clips; treat ≥ ~2450 mV as "external power".
- The panel is rated 0–40 °C. 75 Hz is untested in the cold.

## 5. Design

### 5.1 Screen: layout A

The owner chose layout A with corner tabs from browser mockups. Reference image (1.5× scale, colours from a photo of the panel, made-up names and weather):

![Layout A mockup](2026-12-01-weather-calendar-layout-a.png)

Regions at native 400 × 300 (approximate; exact pixels are the builder's):

| Region | y range | Content |
|---|---|---|
| Weather strip | 0–59 | Condition icon; current outdoor temperature (large); condition text; today's high/low; rain chance; city name. Right side: "INDOOR", indoor temperature (large), humidity. |
| Rule | 60–61 | 2 px black line. |
| Month header | 64–84 | "DECEMBER 2026" left; "Tuesday 1 · Week 49" right. |
| Weekday row | 89–100 | MON … SUN; SUN in red. Week starts on Monday. |
| Month grid | 100–270 | 7 columns × 5 or 6 rows; days of other months blank. |
| Bottom bar | 272–299 | Black bar, light text: next event ("Today: …" when today has one), time of last update, battery icon. |

Day marks (owner's choices):

- **Today**: a solid black rounded square with light text. It is the only solid square in the grid.
- **Holiday**: a red triangular tab in the top-right corner, day number and name in red.
- **Birthday**: an amber (yellow-index) tab in the top-right corner, name in black.
- **Sunday** without an event: red day number.
- Event names are written under the day number in small type. If a day has several events, the tab is red when any of them is a holiday and the cell shows the first name; the bottom bar and the order of names are the builder's call.
- When today has an event, its tab sits on the black square. Give the tab a 1 px light outline there, because dark red on black is hard to see.
- Formats: °C, 24-hour clock, day-month order ("Tuesday 1", "1 December"), ISO 8601 week numbers.

Rules for sharpness (owner goal): the panel has four flat colours and no grey, so everything is drawn on the pixel grid. Use black for small text; never use yellow for text (it is a fill colour only, too pale on the paper); red is fine for text at sizes that stay legible on hardware. The small event-name text (about 9 px) is the riskiest element: verify it on the panel early, and enlarge or abbreviate if it isn't sharp.

### 5.2 Daily schedule

- Active hours default 06:00–23:00, changeable in setup. Time zone fixed to Vietnam (UTC+7, no daylight saving).
- In active hours the device wakes on the hour (about 17 updates a day).
- Each wake: read the AHT20 first (before Wi-Fi warms the board) → read the DS3231 and set system time → connect to Wi-Fi → fetch weather → once a day (first morning wake, or whenever the DS3231 reports a lost clock) sync time from the internet and write it to the DS3231 → draw the frame → `hichi_display_update()` with the AHT20 temperature → compute the next wake from DS3231 time → deep sleep on the ESP32 timer.
- The last update of the evening shows **tomorrow's** forecast in the weather strip, labelled as such, and sets the timer for the first morning wake. Nothing wakes at night.
- The skip-if-unchanged logic stays; in practice the hourly frame changes (update time), so each wake refreshes.

### 5.3 Timekeeping (approach 1b)

- The DS3231 is the clock; the ESP32 timer does the waking. No wake pin is needed for the RTC.
- On boot, the DS3231 time sets the system time. If its oscillator-stop flag is set or it is missing, the time is unknown: try internet time; if that also fails, show a "Clock not set — connect Wi-Fi" screen instead of a calendar (never a guessed date).
- Internet time (SNTP) corrects the DS3231 once a day. The DS3231 holds UTC; conversion to UTC+7 happens in software.
- Sleep length is computed from DS3231 time so wakes land on the hour; the ESP32 timer drift over at most ~7 h is corrected at the next wake.
- The display driver's clock-run logic (RTC memory) keeps working; after a reset the first update always refreshes.

### 5.4 Indoor sensing

- AHT20 on I2C. It replaces the board NTC for display and for the panel's 0–40 °C gate (`temperature_known`, `temperature_c`).
- A temperature offset setting stays (as on stock) for case self-heating.
- If the AHT20 is missing or fails, hide the indoor block and pass "temperature unknown" to the driver.

### 5.5 Calendar, holidays and birthdays

- Gregorian month grid, Monday first.
- Built-in Vietnamese holiday list, each entry can be switched off in setup. Default list (owner can trim):
  - Solar: New Year's Day 1/1; International Women's Day 8/3; Reunification Day 30/4; Labour Day 1/5; Children's Day 1/6; National Day 2/9; Vietnamese Women's Day 20/10; Teachers' Day 20/11; Army Day 22/12; Christmas 25/12.
  - Lunar: Tết (lunar 1/1, 2/1, 3/1), Lantern Festival (15/1), Hùng Kings' Day (10/3), Mid-Autumn Festival (15/8), Kitchen Gods' Day (23/12).
- **Lunar holidays** need the Vietnamese lunar calendar (UTC+7). Recommended: a precomputed table of their solar dates (for example 2026–2060), generated offline by a repo tool and cross-checked against at least two published Vietnamese calendars, with known Tết dates as test vectors (2026-02-17, 2027-02-06). The tool must be an independent implementation of the astronomical method (new moons and solar terms, e.g. from Meeus), not a copy of Ho Ngoc Duc's code. Document the table's last year.
- **Birthdays**: name (short, it must fit a cell) and day/month (year optional), entered in setup, stored in NVS. Up to about 30 entries. They repeat every year on the solar date. 29 February birthdays show on 28 February in non-leap years.

### 5.6 Weather

- Open-Meteo forecast API over HTTPS (ESP-IDF certificate bundle), no API key. Free for non-commercial use; one request an hour is far inside its limits.
- Airport report (amended 2026-12-03, `2026-12-03-airport-weather-design.md`): when an airport is set, a second request an hour gets its METAR from aviationweather.gov, which replaces the current temperature and the current rain, drizzle, thunderstorm or fog. So up to two requests an hour.
- Data: current temperature and weather code, today's and tomorrow's high/low and rain probability. Map WMO weather codes to a small set of icons drawn for this project (clear, partly cloudy, cloudy, fog, drizzle, rain, thunderstorm), in the style of the mockup.
- Location: latitude/longitude plus a display name. Setup offers a list of major Vietnamese cities and a custom latitude/longitude.
- Failure: keep the last good data in RTC memory or NVS. If the data is older than 2 hours, show it with its time ("Weather from 11:00") and an offline mark; if there has never been data, show "No weather yet" in the strip. The calendar always renders.

### 5.7 Setup from a phone

- **Entering setup:** on first boot (no Wi-Fi saved), and by a long press (≥ 3 s) of the button. A short press refreshes now. This needs the button on GPIO2 (see 5.9); until confirmed, setup on first boot only, plus a build-time option to force setup.
- Setup mode starts a Wi-Fi access point with a random WPA2 password, and the e-paper shows the network name, password and address. A captive-portal page (HTTP inside that private network) offers: Wi-Fi network and password, location, airport code (amended 2026-12-03, `2026-12-03-airport-weather-design.md`), active hours, holiday on/off list, birthdays, temperature offset. Changes are sent with POST, never GET.
- Setup mode ends after saving or after 10 minutes, then the normal schedule resumes.
- Settings live in a new NVS namespace. The Wi-Fi password is never logged or shown.

### 5.8 Power

Target: ≥ 2–3 months per charge on 1000 mAh. Estimates (inference, not measured):

| Item | Per month |
|---|---|
| 17 wakes a day: Wi-Fi + HTTPS (~3 s at ~90 mA), refresh (~14 s) | ~70–100 mAh |
| Battery divider (S-03) | ~135 mAh |
| ESP32-C3 deep sleep | ~4 mAh |
| DS3231 powered from 3.3 V | ~70 mAh |
| Regulator, LEDs, anything else on the board | **unknown** |

That gives about 3 months with the DS3231 always powered, about 4 months if its VCC is switched. An always-on LED alone would ruin this, so **measure the sleep current before trusting any estimate.** Firmware measures: keep Wi-Fi time short (saved channel/BSSID, no scanning), sleep the CPU while the panel is busy if practical, read sensors with the radio off.

Low battery: from the battery voltage (GPIO1, ×2, calibrated), show a "Please charge" screen at a threshold set after measuring the 3.3 V droop during Wi-Fi and refresh (start around 3.5 V; S-08), then stop timer wakes. When USB/external power is detected (≥ ~2450 mV reading), show the battery icon as charging rather than a level.

### 5.9 Hardware changes (done by the owner)

1. **Power path first.** Measure P1 with USB in and nothing connected; inspect the PCB for a charger. Fit a LiPo charger with protection (for example a TP4056 module with the DW01 protection chip) between the cell and P1, and make sure USB 5 V from the ESP32 board cannot reach the cell (a diode, or a firm rule to unplug the battery before connecting USB).
2. **Button pin:** confirm SW1 goes to GPIO2, before wiring I2C (continuity check, or the button-pin log in phase 1, section 7). Approach 1b assumes this, because GPIO20/21 carry I2C. If the button is on GPIO21 instead, stop and revisit the pin plan.
3. **I2C bus** on GPIO20 and GPIO21 (which is SDA and which SCL is the builder's call), shared by the AHT20 (0x38) and DS3231 (0x68). One set of pull-ups only (the modules usually carry their own; remove duplicates).
4. **DS3231 module:** remove the coin-cell charging resistor/diode (unsafe with a CR2032) and the power LED. Fit a CR2032. Power: start on the board 3.3 V; if measurement shows the battery target is at risk, power VCC from GPIO0 while awake (requires removing the NTC parts, since the AHT20 replaces the NTC).
5. **AHT20 module:** remove any power LED. Place it away from the ESP32 and regulator, near an opening in the case.
6. Optional, later: raise the battery divider to 100k/100k with 100 nF on GPIO1 (S-03) if more battery life is wanted.

### 5.10 Software structure

- A new ESP-IDF 6.1 app for ESP32-C3 (location and name are the builder's call) using `hichi_display` and `hichi_gfx` through `EXTRA_COMPONENT_DIRS`, like `gfx_demo`.
- Keep layout drawing, calendar/holiday logic, schedule computation and weather-data parsing in plain C with no ESP-IDF calls, so they build in `prototype/host_test`, are unit-tested there, and render frames for `tools/epd-preview.html`.
- ESP-IDF-specific parts: Wi-Fi, HTTPS client, SNTP, I2C drivers for AHT20 and DS3231, NVS settings, setup server, sleep and wake.
- Degrade gracefully when the AHT20 or DS3231 is absent, so software work can start before the hardware changes.
- Fonts: regenerate with `tools/gen_fonts.py` at the sizes the layout needs, keeping the Vietnamese glyph set for later.

### 5.11 Testing

- Host tests: lunar-holiday table against published dates and known Tết dates; month grid for all start weekdays and 28–31-day months, including leap years; next-wake computation across active-hours edges, midnight and month ends; weather JSON parsing with recorded fixtures (including errors); stale-data and low-battery screens; golden-frame renders viewed in the preview tool.
- Hardware (each run owner-approved, app-only): legibility of the small text on the panel; AHT20 and DS3231 on the bus; one-day schedule with real wakes; sleep current; charge used per wake; a two-week battery soak to project battery life; behaviour with Wi-Fi off.

## 6. Approaches considered

**Overall**

1. **Standalone firmware on ESP-IDF** — chosen. Builds on the driver and graphics already proven on this unit; the device needs nothing else to run; the same drawing code renders on the PC for layout work.
2. **Screen drawn by a server** (PC, Raspberry Pi or cloud renders the image; the device downloads it hourly). Easy layout changes, but it needs a computer that is always on, and the screen goes stale when that computer is off. Rejected.
3. **ESPHome.** Rejected: the panel driver would need a rewrite as an ESPHome component, with less control over sleep and drawing.

**Timekeeping and wake**

- a. **No DS3231**, ESP32 timer plus internet time. Least wiring, but no date after a reset while Wi-Fi is down. Rejected: a calendar must always know the date.
- b. **DS3231 keeps time, ESP32 timer wakes** — chosen. Correct date through resets and outages; needs no deep-sleep wake pin.
- c. **DS3231 alarm wakes the ESP32.** Same accuracy as b but needs a scarce wake pin (GPIO0–5): sharing GPIO2 with the button or freeing GPIO0. More wiring for no extra benefit. Rejected.

## 7. Phases, prerequisites and order

The owner decided (2026-12-01) to build the prototype on **USB power** and to do the battery work later.

**Phase 1 — prototype on USB power.** P1 stays empty: no cell is connected while S-01 is open. The firmware's "external power" path (battery reading ≥ ~2450 mV) is what runs; the battery icon shows external power. Before the AHT20 and DS3231 are soldered to GPIO20/21, find out which pin the button uses: either a continuity check, or the first on-device build logs the levels of GPIO2 and GPIO21 while the owner presses the button (inputs only, no extra hardware). Suggested order, left to the planner: host-rendered layout → on-device static screen with the button-pin log → Wi-Fi, weather and time → AHT20 and DS3231 → setup page.

**Phase 2 — battery.** Section 5.9 item 1 (power path, charger with protection) and a baseline sleep-current measurement, then the LiPo, the low-battery screen on hardware, power measurements and a battery soak test. The low-battery logic can be written and host-tested in phase 1, but it is only verified here.

Software that needs no hardware changes (layout, calendar, holidays, weather parsing, host rendering) can start at once. Update `HANDOFF.md` §1 and §7 as milestones change.

## 8. Decisions made in this conversation

**Owner's decisions:** layout A; corner tabs for events and a solid black square for today; no lunar dates on screen; English interface for now; hourly updates during the day and none at night; Vietnamese holidays and birthdays on the calendar; AHT20 for indoor readings; DS3231 for time; 3.7 V 1000 mAh LiPo with at least 2–3 months per charge; standalone ESP-IDF firmware (1) with the DS3231 keeping time and the ESP32 timer waking (b); prototype on USB power first, with the power-path, charger and sleep-current work deferred to a later battery phase.

**Assistant's calls (owner can change):** Open-Meteo as the weather source; active hours 06:00–23:00; tomorrow's forecast on the last evening screen; Monday-first week; the default holiday list; lunar holidays from a precomputed table; birthdays by solar date; fixed UTC+7; long-press for setup, short press to refresh; 2-hour staleness limit; °C, 24-hour clock and ISO week numbers; light outline on a tab that sits on today's square; DS3231 holding UTC; low-battery screen and threshold method; DS3231 on 3.3 V first, switched VCC only if measurements require it; no OTA in the first version.

## 9. Left to the builder

App name and location; module boundaries; exact pixel positions and font sizes within section 5.1; icon drawings; JSON parser (ESP-IDF's cJSON is fine); HTTP and captive-portal details; I2C pin order and speed; retry and timeout values; NVS key names; exact holiday-table range; how multiple events on one day are listed.
