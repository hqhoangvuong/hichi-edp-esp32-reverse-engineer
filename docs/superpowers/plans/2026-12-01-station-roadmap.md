# Weather and Calendar Station: Roadmap

Tracking checklist for the replacement firmware described in `docs/superpowers/specs/2026-12-01-weather-calendar-firmware-design.md`. Tick a box when the task is done and committed. Plans 1–4 have detailed plans; Plan 5 is a provisional task list and gets its own detailed plan when the previous plan is done.

Marks: **[owner, hardware]** = a hardware job the owner does; **[approval]** = flashing needs the owner's yes for that run (app-only, AGENTS.md).

## Plan 1: Calendar screen

Detailed plan: `docs/superpowers/plans/2026-12-01-station-1-calendar-screen.md`

- [x] 1. Fonts: six new sizes, generated from the exact Noto Sans 2.015 files; existing fonts unchanged
- [x] 2. Date math: leap years, month lengths, weekdays, ISO week numbers
- [x] 3. Lunar holiday table 2026–2060 from our own tool, checked against reference dates and two published calendars
- [x] 4. Holidays (15), birthdays and the next event
- [x] 5. Weather icons (7) and battery icon
- [x] 6. Screen texts and grid geometry (4, 5 or 6 rows)
- [x] 7. Screen drawing (layout A) and 7 host renders checked in the preview tool
- [x] 8. Device app: sample screen and button-pin log **[approval]**; owner checks small-text sharpness

## Plan 2: Time, Wi-Fi and weather (USB power)

- [x] 1. Git-ignored local settings file for Wi-Fi and city
- [x] 2. Schedule logic: on-the-hour wakes, 23:00–06:00 pause, evening "tomorrow" update, daily time sync
- [x] 3. Open-Meteo request and response parsing; weather codes to the 7 icons (tested with recorded replies)
- [x] 4. Weather memory across deep sleep; stale after 2 hours
- [x] 5. Wi-Fi connect: fast reconnect, time limit, radio off afterwards
- [x] 6. HTTPS download with size limit and timeout
- [x] 7. Internet time and the "Clock not set" screen
- [x] 8. Hourly cycle: time, weather, draw, refresh, deep sleep
- [ ] 9. One-day run on the Hichi **[approval]** — ran in part 2026-12-02; the rest skipped by owner decision (see `prototype/station/README.md`)

## Plan 3: SHT3x and DS3231 (needs the button on GPIO2; designed for an AHT20)

Detailed plan: `docs/superpowers/plans/2026-12-02-station-3-aht20-ds3231.md`

- [x] 1. Module preparation and wiring to GPIO20/21 **[owner, hardware]** (owner report, including the removed coin-cell charging part)
- [x] 2. I2C bus check at boot
- [x] 3. DS3231 driver (UTC, stopped-clock detection)
- [x] 4. SHT3x driver (checksum, °C and %RH)
- [x] 5. DS3231 as the clock; internet time corrects it
- [x] 6. SHT3x indoor readings, offset, panel 0–40 °C gate, graceful absence
- [ ] 7. Hardware run **[approval]**; thermometer comparison and clock without Wi-Fi **[owner, hardware]** — ran in part 2026-12-02; the rest skipped by owner decision (see `prototype/station/README.md`)

## Plan 4: Setup from a phone

Detailed plan: `docs/superpowers/plans/2026-12-02-station-4-phone-setup.md`

- [x] 1. Saved settings with validation (Wi-Fi, city, hours, holidays, offset, up to 30 birthdays)
- [x] 2. Button: wake, short press refresh, long press (≥ 3 s) setup
- [x] 3. Setup screen on the e-paper (network, password, address)
- [x] 4. Access point and captive portal (random password, 10-minute limit)
- [x] 5. Setup page: Wi-Fi, city, hours, holidays, birthdays
- [x] 6. Save and restart; first boot opens setup
- [ ] 7. Full setup from a phone **[approval]** — ran in part 2026-12-03; the rest skipped by owner decision (see `prototype/station/README.md`)

## Plan 5: Battery

- [ ] 1. Measure P1 with USB in; look for a charger chip **[owner, hardware]**
- [ ] 2. Baseline sleep current **[owner, hardware]**
- [ ] 3. Charger with protection; no USB 5 V on the cell **[owner, hardware]**
- [ ] 4. Battery reading calibration and percentage
- [ ] 5. Low-battery threshold, "Please charge" screen, stop waking
- [ ] 6. Charge per update measured; shorter Wi-Fi time
- [x] 7. Only if needed: DS3231 powered only while awake **[owner, hardware]** — done 2026-12-08: both modules take VCC from GPIO0 (NTC removed), 0 V in deep sleep (owner measured), both found and the time kept (see `prototype/station/README.md`); the current saved and the boot-time feed through SCL are not measured
- [ ] 8. Two-week battery soak and battery-life estimate

## Airport weather

Design `docs/superpowers/specs/2026-12-03-airport-weather-design.md`, plan `docs/superpowers/plans/2026-12-03-station-airport-weather.md`: the current temperature and rain, drizzle, thunderstorm or fog from an airport's METAR report, for an airport code set on the setup page.

- [x] 1. Report parsing and merging (host-tested)
- [x] 2. The airport setting: setup page, saved settings version 2 (version 1 refused, no migration)
- [x] 3. The second request after the forecast, and the docs (builds; not run on hardware)
- [ ] 4. Hardware run **[approval]**: settings entered again with airport `VVTS`, one wake with a report used, one with the airport empty
