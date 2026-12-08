# Airport weather for the station: short design

Status: approved by the owner on 2026-12-03. Amends sections 5.6 and 5.7 of `2026-12-01-weather-calendar-firmware-design.md`.

## Intent

The owner lives near Tan Son Nhat airport (VVTS) and wants the current weather to be more accurate than Open-Meteo's. The airport's METAR reports are measurements; Open-Meteo's current values come from a model.

## Evidence (desk check on the PC, 2026-12-02 18:10 UTC, not a hardware test)

- 48 on-the-hour VVTS reports against Open-Meteo's hourly values for the airport: mean absolute difference 0.8 °C, largest 3.0 °C. Reports are whole degrees.
- Light rain was reported in 2 of those hours and Open-Meteo had none; Open-Meteo had drizzle in 2 others that the airport did not report.
- 96 reports in 48 hours, at :00 and :30. Median arrival 5.7 minutes after the observation, worst 89.
- `https://aviationweather.gov/api/data/metar?ids=VVTS&format=json` answered without a key, in about 400 bytes. Its documentation sets a limit of 100 requests a minute and asks for a custom User-Agent.
- The certificate chain verified on the PC up to DigiCert Global Root G2. ESP-IDF 6.1's full certificate list (`cacrt_all.pem`), which the station build uses, contains this root.

Two days of data, and the airport is not the owner's home.

## Goals

- Temperature, rain, thunderstorm and fog on the current-weather screen come from the airport when a recent report is available.
- Any airport can be set from the phone; empty means off.
- A missing, old or unusable report leaves the screen as it is today.

## Not included

- Clouds from the airport ("CAVOK" and "NSC" can miss high cloud), TAF forecasts, humidity, wind.
- Any change to the forecast: high/low, rain chance and the evening screen stay with Open-Meteo, except the raise below.
- Migration of saved settings (owner's decision).
- A check that the airport is near the chosen city.

## Constraints

- Parsing and merging are plain C, host-tested. No new library: the existing jsmn parser and `weather_fetch()` are used.
- The panel driver and its evidence JSON are not touched.
- Flashing is app-only and needs the owner's approval for that run.

## Approaches

| Approach | Trade-off |
|---|---|
| 1. Automatic within about 15 km of VVTS | No settings change; no off switch, other airports need a code change |
| **2. Airport code on the setup page (owner's pick)** | Any airport, can be switched off; new field, new settings version |
| Always VVTS | Dropped: wrong weather for any other city |

The owner chose 2 and will re-enter all settings instead of having them migrated.

## Design

**Setting.** `airport`, four letters (ICAO code) or empty; default empty. Lower case is accepted and stored in upper case; anything else is refused with a message on the page. The page gets one field after the longitude: "Airport code for current weather, e.g. VVTS (empty: off)".

**Saved form.** Version 2, which adds the airport code. Version 1 is rejected, so the first boot of the new app uses the defaults and opens setup; the owner re-enters everything, including holidays and birthdays. The largest record grows from 755 to 760 bytes, within the 800-byte limit.

**Fetch.** After a successful Open-Meteo download and only when an airport is set, a second HTTPS request gets the report. It is skipped when Open-Meteo failed: the cached weather is then shown as today. The existing 10 s timeout applies, so an unreachable server can keep the station awake about 10 s longer.

**Accepting a report.** The reply must hold the requested airport, a temperature and an observation time at most 90 minutes old and at most 5 minutes in the future. Otherwise Open-Meteo's values stand.

**Merging**, before the weather is cached (so the cache and its 2-hour stale rule do not change):

- Temperature: the report's. Today's high and low are widened if it lies outside them.
- Sky, strongest first, from `wxString`:

| Report | Shown |
|---|---|
| Thunderstorm (`TS`), also nearby (`VCTS`) | Thunderstorm |
| Rain or showers (`RA`, `SH`) | Rain |
| Drizzle (`DZ`) | Drizzle |
| Fog (`FG`) | Fog |
| None of these | Open-Meteo's sky; its drizzle, rain, fog or thunderstorm becomes Cloudy |

- Other nearby (`VC…`) and recent (`RE…`) weather, shallow or patchy fog (`MIFG`, `BCFG`, `PRFG`), mist and haze do not count.

**Log.** One line: the report used, rejected or not fetched. It names no place other than the airport code.

## Testing

- Host: URL, reply parsing (good, empty, wrong airport, missing temperature, old, future, broken JSON), each row of the sky table, high/low widening, the setting's checks, form and page, version 1 rejected, size limits. The existing test that uses version 2 as the unknown version has to change.
- Hardware, owner-approved: re-entering the settings, one wake with a report used, and one with the airport empty.

## Docs to update

`prototype/station/README.md`, sections 5.6 and 5.7 of the main design, `station-roadmap.md`, `HANDOFF.md` sections 1 and 7.

## Calls made by the assistant (owner can change)

90-minute limit; `VCTS` shown as a thunderstorm; Cloudy when Open-Meteo is wet and the airport is dry; widening high and low; METAR only after a successful Open-Meteo download; not skipping the request before the evening screen, where it is not shown.

## Left to the builder

Names, file split, exact wording of messages and log lines.
