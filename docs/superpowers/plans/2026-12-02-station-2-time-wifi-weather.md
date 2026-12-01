# Weather and Calendar Station, Plan 2: Time, Wi-Fi and Weather Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Turn `prototype/station` from a sample screen into a working hourly station on USB power: real time from the internet, real weather from Open-Meteo, updates on the hour during active hours, nothing at night, deep sleep in between, and honest screens when Wi-Fi, the weather service or the clock fail.

**Architecture:** All decisions stay in plain C inside `prototype/components/hichi_station` and are host-tested: UTC+7 time conversion and the wake schedule, the Open-Meteo URL and reply parser (vendored `jsmn` tokenizer), building the screen's weather from a cached forecast, and the "Clock not set" screen. `prototype/station` gets thin ESP-IDF modules (Wi-Fi, HTTPS download, SNTP) and a wake cycle in `station_main.c` that ties them together and keeps the forecast and the last sync time in RTC memory across deep sleep. Settings come from `idf.py menuconfig` (stored in the git-ignored `sdkconfig`) until plan 4's setup page.

**Tech Stack:** C11, ESP-IDF 6.1 (`esp_wifi`, `esp_http_client` + `esp_crt_bundle`, `esp_netif_sntp`, deep sleep), jsmn 1.1.0 (MIT), GNU make + gcc in WSL `archlinux` for host tests.

**Spec:** `docs/superpowers/specs/2026-12-01-weather-calendar-firmware-design.md` (sections 5.2, 5.3, 5.6, 5.8, 7). Roadmap: `docs/superpowers/plans/2026-12-01-station-roadmap.md` (Plan 2). Plan 1 for conventions: `docs/superpowers/plans/2026-12-01-station-1-calendar-screen.md`.

## Global Constraints

- Everything in Plan 1's Global Constraints still holds (ESP-IDF 6.1, app-only flashing with owner approval, no new panel commands, plain-C `hichi_station`, frame format, yellow never for text, fonts only via `tools/gen_fonts.py`, English UI, °C, 24-hour clock, ISO weeks, Monday-first, commit style, never commit `sdkconfig`/`*.bin`/`build/`).
- Time zone fixed to Vietnam, UTC+7, no daylight saving (spec 5.2). Conversion is done in `hichi_station`, not with the C library's `TZ`.
- Active hours default 06:00–23:00 (spec 5.2): updates on the hour from the start hour to the end hour inclusive; nothing in between.
- A clock is valid only from 2026-01-01T00:00:00Z (1767225600). Never draw a calendar with an invalid clock (spec 5.3: "never a guessed date").
- Weather: Open-Meteo over HTTPS with the ESP-IDF certificate bundle, no API key; one request per wake (spec 5.6). Data older than 2 hours is stale (spec 5.6).
- Wi-Fi credentials, place and coordinates live only in `prototype/station/sdkconfig` (git-ignored) until plan 4. Never log, print, commit or echo the Wi-Fi name or password; the owner types them, not the agent.
- The radio is switched off before the panel refresh and before deep sleep (spec 5.8).
- Prototype runs on USB power; P1 stays empty (spec 7). The battery icon shows external power.
- Strings the user sees go in `prototype/components/hichi_station/screen_text.c` (Plan 1 review, deferred minor 2).
- Commands: host tests and builds as in Plan 1 (`HT make -C prototype/host_test test`; `idf.py --no-ccache build` in `prototype/station` after the v6.1 PowerShell profile).

## Review Focus

1. **Wakes a little early or late around the hour, the night boundary or midnight** (timer drift of up to a minute): exactly one update per hour and the evening screen only on the last update of the day. Test: Task 1 `test_next_wake_guard`.
2. **A reset or power cut with no internet:** no guessed date; "Clock not set" until a sync works, retried every 15 minutes. Tests: Task 1 `test_clock_valid` and `test_sync_due`, Task 4 `test_clock_not_set_screen`; Task 6 cycle.
3. **Router down or Open-Meteo failing at a wake:** the screen still refreshes with the right time and the last forecast, marked offline after 2 hours; the radio is off afterwards. Tests: Task 3 `test_build_stale` and `test_build_yesterday`; hardware step in Task 7.
4. **Malformed, truncated, error or oversized replies:** treated as a failed fetch; the cache is not touched. Tests: Task 2 `test_parse_rejects`; Task 5 size limit.
5. **A cached forecast whose dates do not match today** (fetched yesterday or earlier): the matching day is used or the strip shows no weather, never the wrong day's numbers. Test: Task 3 `test_build_yesterday` and `test_build_too_old`.

---

### Task 1: UTC+7 time and the wake schedule

**Files:**
- Create: `prototype/components/hichi_station/include/station_schedule.h`, `prototype/components/hichi_station/schedule.c`
- Test: `prototype/host_test/test_station_schedule.c` (append `test_station_schedule` to `STATION_TESTS`)

**Interfaces:**
- Consumes: `station_date_t`, `station_days_from_civil`, `station_civil_from_days` (Plan 1).
- Produces (`station_schedule.h`):

```c
enum { STATION_UTC_OFFSET_S = 7 * 3600, STATION_WAKE_GUARD_S = 300 };
#define STATION_CLOCK_VALID_FROM 1767225600LL  // 2026-01-01T00:00:00Z
typedef struct { station_date_t date; uint8_t hour, minute, second; } station_local_t;
typedef struct { uint8_t start_hour, end_hour; } station_hours_t;  // valid when start < end <= 23
typedef struct { int64_t wake_utc; bool last_of_day; } station_next_t;

station_local_t station_local_from_utc(int64_t utc_s);
bool station_clock_valid(int64_t utc_s);
// First full local hour h with h > now + STATION_WAKE_GUARD_S whose hour lies in
// [start_hour, end_hour]; otherwise start_hour on the next possible day.
// Invalid hours fall back to 06..23. last_of_day: the wake is on a later local date.
station_next_t station_next_wake(int64_t now_utc, station_hours_t hours);
// True when the clock is invalid, there was no sync yet (last_sync_utc == 0) or the
// last sync was on an earlier local date.
bool station_time_sync_due(int64_t now_utc, int64_t last_sync_utc);
```

- [ ] **Step 1: Write the failing tests** in `test_station_schedule.c`. Use a helper `L(y, m, d, h, min)` that returns the UTC seconds of that UTC+7 local time (`days_from_civil * 86400 + h * 3600 + min * 60 - 7 * 3600`), and `H = {6, 23}`.
  - `test_local_from_utc`: `station_local_from_utc(L(2026, 12, 1, 14, 0))` is 2026-12-01 14:00:00; `L(2026, 12, 31, 23, 59) + 60` gives 2027-01-01 00:00:00; `1767225600` gives 2026-01-01 07:00:00.
  - `test_clock_valid` (Review Focus 2): `1767225599` invalid, `1767225600` valid, `0` invalid.
  - `test_next_wake`: from 14:00 → 15:00 same day, `last_of_day` false; from 22:00 → 23:00, false; from 23:00 → next day 06:00, true; from 02:00 (a reset at night) → 06:00 same day, false; from 2026-12-31 23:00 → 2027-01-01 06:00, true.
  - `test_next_wake_guard` (Review Focus 1): from 13:59:50 → 15:00; from 14:04 → 15:00; from 14:56 → 16:00; from 22:58 → next day 06:00 with `last_of_day` true; from 05:59:50 → 07:00, false.
  - `test_next_wake_hours`: `{23, 6}` and `{6, 24}` behave like `{6, 23}`; with `{0, 23}`, from 23:00 → next day 00:00, true.
  - `test_sync_due` (Review Focus 2): due when the clock is invalid, when `last_sync_utc == 0`, and at 2026-12-02 06:00 after a sync at 2026-12-01 06:00; not due at 2026-12-01 14:00 after a sync at 2026-12-01 06:00.

- [ ] **Step 2: Run them to verify they fail.** `HT make -C prototype/host_test build/test_station_schedule` — Expected: `station_schedule.h: No such file or directory`.

- [ ] **Step 3: Implement `schedule.c`** with integer arithmetic only (floor division for negative values is not needed: valid clocks are positive).

- [ ] **Step 4: Run them to verify they pass.** `HT 'make -C prototype/host_test build/test_station_schedule && prototype/host_test/build/test_station_schedule'` — Expected: `all checks passed`.

- [ ] **Step 5: Commit** with message "Add station wake schedule and UTC+7 time"; tick roadmap Plan 2 item 2.

---

### Task 2: Open-Meteo request and reply

**Files:**
- Create: `prototype/components/hichi_station/third_party/jsmn/jsmn.h`, `prototype/components/hichi_station/third_party/jsmn/LICENSE` (jsmn v1.1.0, unchanged)
- Create: `prototype/components/hichi_station/include/station_forecast.h`, `prototype/components/hichi_station/forecast.c`
- Create: `prototype/host_test/fixtures/open_meteo_hanoi.json`, `prototype/host_test/fixtures/open_meteo_error.json`
- Modify: `prototype/components/hichi_station/CMakeLists.txt` (`PRIV_INCLUDE_DIRS "third_party/jsmn"`), `prototype/host_test/Makefile` (`-I$(STATION)/third_party/jsmn`)
- Test: `prototype/host_test/test_station_forecast.c` (append `test_station_forecast` to `STATION_TESTS`)

**Interfaces:**
- Consumes: `station_date_t`, `station_sky_t`.
- Produces (`station_forecast.h`):

```c
typedef struct {
    station_date_t day[2];       // local dates of daily[0] and daily[1]
    int8_t high_c[2], low_c[2];  // rounded half away from zero
    uint8_t rain_pct[2];         // precipitation_probability_max; null -> 0
    station_sky_t sky[2];
    int8_t temp_c;               // current temperature_2m, rounded
    station_sky_t sky_now;       // current weather_code
} station_forecast_t;

station_sky_t station_sky_from_wmo(int code);
// Writes the request URL; false when latitude/longitude are not plain decimal
// numbers ([-]digits[.digits]) or the URL does not fit.
bool station_forecast_url(const char *latitude, const char *longitude, char *out, size_t size);
// False for anything but a complete reply with both days; out is then untouched.
bool station_forecast_parse(const char *json, size_t len, station_forecast_t *out);
```

URL (exact): `https://api.open-meteo.com/v1/forecast?latitude=<lat>&longitude=<lon>&current=temperature_2m,weather_code&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max&timezone=Asia%2FBangkok&forecast_days=2` (Asia/Bangkok is UTC+7 without daylight saving, like Vietnam; the reply below was fetched with it).

WMO mapping: 0 → CLEAR; 1, 2 → PARTLY_CLOUDY; 3 → CLOUDY; 45, 48 → FOG; 51–57 → DRIZZLE; 61–67 and 80–82 → RAIN; 95–99 → THUNDER; anything else (snow 71–77, 85–86, unknown) → CLOUDY.

Parser rules: tokenise with jsmn (`#define JSMN_STATIC` in `forecast.c` only; up to 128 tokens; more → reject). Required: `current.temperature_2m`, `current.weather_code`, `daily.time[0..1]` as `"YYYY-MM-DD"`, `daily.weather_code[0..1]`, `daily.temperature_2m_max[0..1]`, `daily.temperature_2m_min[0..1]`. `daily.precipitation_probability_max[i]` may be `null` (→ 0); values are clamped to 0..100. A top-level `"error": true`, any missing field, a temperature outside −60..60 °C, or a date that does not parse → reject. Numbers with `strtod` (no libm).

- [ ] **Step 1: Add jsmn and the fixtures.** Download jsmn v1.1.0 `jsmn.h` and `LICENSE` from `https://raw.githubusercontent.com/zserge/jsmn/v1.1.0/` into a new empty folder, check `sha256sum`: `1ed6154dedf009212a08a397e9c4ed50a0ce31d5a8301bb294e137ae3188c13b  jsmn.h`, `4675b94a50d2afe811c52785463c854f1156056632cce17cc7133939eac8ed55  LICENSE`, then copy them into `third_party/jsmn/`. Write the fixtures exactly:

`open_meteo_hanoi.json` (a real reply, 2026-12-02):
```json
{"latitude":21.05448,"longitude":105.807106,"generationtime_ms":0.22554397583007812,"utc_offset_seconds":25200,"timezone":"Asia/Bangkok","timezone_abbreviation":"GMT+7","elevation":10.0,"current_units":{"time":"iso8601","interval":"seconds","temperature_2m":"°C","weather_code":"wmo code"},"current":{"time":"2026-12-02T00:15","interval":900,"temperature_2m":22.2,"weather_code":51},"daily_units":{"time":"iso8601","weather_code":"wmo code","temperature_2m_max":"°C","temperature_2m_min":"°C","precipitation_probability_max":"%"},"daily":{"time":["2026-12-02","2026-12-03"],"weather_code":[51,51],"temperature_2m_max":[28.2,28.3],"temperature_2m_min":[21.8,22.0],"precipitation_probability_max":[76,47]}}
```

`open_meteo_error.json`:
```json
{"error":true,"reason":"Latitude must be in range of -90 to 90°. Given: 999.0."}
```

- [ ] **Step 2: Write the failing tests** in `test_station_forecast.c` (read fixtures from `fixtures/` relative to the working directory `prototype/host_test`; the `test:` recipe runs from there):
  - `test_url`: the exact URL above for `"21.0245"`, `"105.8412"`; false for `"21.0&x=1"`, `""`, `"1e5"`, and for a 64-byte buffer.
  - `test_wmo`: 0 CLEAR, 1 and 2 PARTLY_CLOUDY, 3 CLOUDY, 45 and 48 FOG, 51 and 57 DRIZZLE, 61, 67, 80, 82 RAIN, 71 CLOUDY, 95 and 99 THUNDER, −1 and 1000 CLOUDY.
  - `test_parse_hanoi`: true; day[0] 2026-12-02, day[1] 2026-12-03; temp_c 22; sky_now DRIZZLE; high {28, 28}; low {22, 22}; rain {76, 47}; sky {DRIZZLE, DRIZZLE}.
  - `test_parse_rounding_and_null`: an inline reply (same shape) with temperature_2m −3.5, max {24.5, 23.4}, min {−0.5, 16.6}, precipitation `[null, 130]` → temp −4, high {25, 23}, low {−1, 17}, rain {0, 100}.
  - `test_parse_rejects` (Review Focus 4): the error fixture; the Hanoi fixture cut at 300 bytes; the Hanoi fixture with `"daily"` renamed `"dayly"`; one `daily.time` entry only; temperature_2m 200.0; a reply with 200 extra array elements (token overflow) — each returns false and leaves a pre-filled `out` byte-identical.

- [ ] **Step 3: Run them to verify they fail.** `HT make -C prototype/host_test build/test_station_forecast` — Expected: `station_forecast.h: No such file or directory`.

- [ ] **Step 4: Implement `forecast.c`.**

- [ ] **Step 5: Run them to verify they pass.** `HT 'make -C prototype/host_test build/test_station_forecast && cd prototype/host_test && build/test_station_forecast'` — Expected: `all checks passed`. Then `HT make -C prototype/host_test test` — Expected: all pass.

- [ ] **Step 6: Commit** with message "Add Open-Meteo request and reply parser" (body: jsmn v1.1.0, MIT, with its SHA-256); tick roadmap Plan 2 item 3.

---

### Task 3: Weather memory and the screen's weather

**Files:**
- Modify: `prototype/components/hichi_station/include/station_forecast.h`, `prototype/components/hichi_station/forecast.c`
- Test: `prototype/host_test/test_station_forecast.c` (new test functions)

**Interfaces:**
- Consumes: Task 1 (`station_local_from_utc`), Task 2 (`station_forecast_t`), Plan 1 (`station_weather_t`, `STATION_WEATHER_*`).
- Produces:

```c
enum { STATION_STALE_AFTER_S = 2 * 3600 };
typedef struct {
    bool valid;
    int64_t fetched_utc;
    station_forecast_t forecast;
} station_weather_cache_t;  // kept in RTC memory by the app

// Builds the strip's weather for the update at now_utc. evening selects
// tomorrow's forecast (Task 1's last_of_day). place is copied (cut to fit).
void station_weather_build(const station_weather_cache_t *cache, int64_t now_utc, bool evening,
                           const char *place, station_weather_t *out);
```

Rules: no cache → mode NONE. Target date = today (local) or tomorrow when `evening`; use the forecast day equal to the target; none → mode NONE. CURRENT: `temp_c` and `sky` from the current conditions, high/low/rain from the target day. TOMORROW: everything from the target day. `stale` when `now_utc - fetched_utc > STATION_STALE_AFTER_S`; `fetched_date`, `fetched_hour`, `fetched_minute` are the local time of `fetched_utc`.

- [ ] **Step 1: Write the failing tests** (cache built from the Hanoi fixture, fetched at local 2026-12-02 00:15 unless stated):
  - `test_build_none`: invalid cache → NONE.
  - `test_build_current`: now 2026-12-02 00:20 → CURRENT, temp 22, sky DRIZZLE, high 28, low 22, rain 76, not stale, place "Hanoi".
  - `test_build_stale` (Review Focus 3): now 2026-12-02 02:16 → stale, fetched date 2026-12-02 at 00:15; now 02:15 → not stale (exactly 2 h).
  - `test_build_evening`: now 2026-12-02 23:00, evening → TOMORROW with day[1] values (high 28, low 22, rain 47).
  - `test_build_yesterday` (Review Focus 3, 5): fetched 2026-12-02 00:15, now 2026-12-03 09:00, not evening → CURRENT with day[1]'s high/low/rain (28/22/47), stale, fetched_date 2026-12-02.
  - `test_build_too_old` (Review Focus 5): now 2026-12-04 09:00 → NONE; evening at 2026-12-03 23:00 (target 12-04) → NONE.

- [ ] **Step 2: Run them to verify they fail.** Build fails: `station_weather_build` undeclared.

- [ ] **Step 3: Implement `station_weather_build`** in `forecast.c`.

- [ ] **Step 4: Run them to verify they pass**, then the whole suite.

- [ ] **Step 5: Commit** with message "Build the screen's weather from the cached forecast"; tick roadmap Plan 2 item 4 (the RTC-memory part lands in Task 6).

---

### Task 4: "Clock not set" screen

**Files:**
- Modify: `prototype/components/hichi_station/include/station_screen.h`, `prototype/components/hichi_station/screen_text.c`, `prototype/components/hichi_station/screen_draw.c`
- Modify: `prototype/host_test/render_station.c` (writes `station_clock_not_set.bin`)
- Test: `prototype/host_test/test_station_screen.c` (new test function)

**Interfaces:**
- Produces:

```c
// Full-screen notice: title centred in bold 20 px on y 120..150, detail lines
// centred in 12 px below it, power icon in the bottom bar as on the calendar.
void station_clock_not_set_draw(const station_power_t *power, uint8_t frame[HICHI_GFX_FRAME_BYTES]);
```

Text (exact, in `screen_text.c`): title `"Clock not set"`; detail lines `"Waiting for Wi-Fi to get the time."` and `"Next try in 15 minutes."`.

- [ ] **Step 1: Write the failing test** `test_clock_not_set_screen` (Review Focus 2): after drawing, rows 120–150 contain black pixels; rows 0–99 contain only white (no calendar, no weather, no date); the bottom bar row 273 is black.

- [ ] **Step 2: Run it to verify it fails** (undeclared `station_clock_not_set_draw`).

- [ ] **Step 3: Implement it**; add the render to `render_station.c`.

- [ ] **Step 4: Run the suite and the renders**; open `station_clock_not_set.bin` in `tools/epd-preview.html`.

- [ ] **Step 5: Commit** with message "Add the Clock not set screen".

---

### Task 5: Settings, partition layout and the network modules

**Files:**
- Create: `prototype/station/main/Kconfig.projbuild`
- Create: `prototype/station/partitions.csv`
- Modify: `prototype/station/sdkconfig.defaults`
- Create: `prototype/station/main/wifi_link.h`, `wifi_link.c`, `weather_fetch.h`, `weather_fetch.c`, `time_sync.h`, `time_sync.c`
- Modify: `prototype/station/main/CMakeLists.txt`

**Interfaces:**
- Produces (ESP-IDF only, verified by build here and on hardware in Task 7):

```c
// wifi_link.h — station mode; tries the channel/BSSID of the last success first
// (kept in RTC memory), then a normal scan. Never logs the SSID or password.
esp_err_t wifi_link_up(const char *ssid, const char *password, int timeout_ms, int *elapsed_ms);
void wifi_link_down(void);  // disconnect, stop, deinit: radio off

// weather_fetch.h — HTTPS GET with esp_crt_bundle_attach, timeout_ms for the
// whole request, at most size - 1 bytes (larger body -> ESP_ERR_INVALID_SIZE),
// HTTP status other than 200 -> ESP_FAIL. Body is NUL-terminated.
esp_err_t weather_fetch(const char *url, char *body, size_t size, size_t *length, int timeout_ms);

// time_sync.h — SNTP from pool.ntp.org with esp_netif_sntp_init/
// esp_netif_sntp_sync_wait/esp_netif_sntp_deinit; sets the system clock.
esp_err_t time_sync(int timeout_ms);
```

Values: Wi-Fi timeout 10,000 ms; HTTP timeout 10,000 ms; body buffer 4096 bytes; SNTP timeout 10,000 ms.

`Kconfig.projbuild` — menu "Station settings (until the setup page)": `STATION_WIFI_SSID` (string, default ""), `STATION_WIFI_PASSWORD` (string, default ""), `STATION_PLACE` (string, default "Hanoi"), `STATION_LATITUDE` (string, default "21.0245"), `STATION_LONGITUDE` (string, default "105.8412"), `STATION_ACTIVE_START_HOUR` (int 0–23, default 6), `STATION_ACTIVE_END_HOUR` (int 0–23, default 23).

`partitions.csv` — the Hichi's own table (HANDOFF §4), so `idf.py` checks the app against the real 0x1E0000 slot. It is used for the build only; flashing stays app-only at 0x10000:

```
# Name,   Type, SubType,  Offset,   Size
nvs,      data, nvs,      0x9000,   0x5000
otadata,  data, ota,      0xe000,   0x2000
app0,     app,  ota_0,    0x10000,  0x1E0000
app1,     app,  ota_1,    0x1F0000, 0x1E0000
spiffs,   data, spiffs,   0x3D0000, 0x20000
coredump, data, coredump, 0x3F0000, 0x10000
```

`sdkconfig.defaults` adds `CONFIG_PARTITION_TABLE_CUSTOM=y`, `CONFIG_PARTITION_TABLE_CUSTOM_FILENAME="partitions.csv"` and `CONFIG_ESP_MAIN_TASK_STACK_SIZE=8192` (TLS runs on the main task). No credentials in it.

- [ ] **Step 1: Write the files above.** `main/CMakeLists.txt` adds the three sources and `PRIV_REQUIRES` `esp_wifi esp_netif esp_event esp_http_client esp-tls mbedtls nvs_flash`; drop `button_probe.c` (Plan 1's probe has done its job; its result is recorded).

- [ ] **Step 2: Check the secrets stay local.** `git check-ignore prototype/station/sdkconfig` — Expected: the path is printed. `git grep -n "STATION_WIFI_PASSWORD" -- prototype/station ':!prototype/station/main/Kconfig.projbuild'` — Expected: matches only in `.c` files reading `CONFIG_STATION_WIFI_PASSWORD`, none in committed config.

- [ ] **Step 3: Build.** `idf.py --no-ccache build` then `idf.py size` — Expected: no warnings; `hichi_station.bin binary size … Smallest app partition is 0x1e0000 bytes` with space free.

- [ ] **Step 4: Commit** with message "Add station settings and network modules".

---

### Task 6: The hourly wake cycle

**Files:**
- Modify: `prototype/station/main/station_main.c`
- Modify: `prototype/station/README.md`

**Interfaces:**
- Consumes: Tasks 1–5, Plan 1's `station_screen_draw`, `hichi_display_update`.

Cycle (one wake, then deep sleep; RTC memory: `station_weather_cache_t cache`, `int64_t last_sync_utc`):
1. Log `wake: cause=<timer|reset>` and, if valid, the local time.
2. If `CONFIG_STATION_WIFI_SSID` is set: `wifi_link_up`. If up: `time_sync` when `station_time_sync_due` (store `last_sync_utc` on success); if the clock is valid, `station_forecast_url` → `weather_fetch` → `station_forecast_parse` → on success replace the cache with `fetched_utc = now`. Always `wifi_link_down` before drawing.
3. If the clock is invalid: `station_clock_not_set_draw` (power external), `hichi_display_update`, deep sleep 900 s.
4. Otherwise: `station_next_wake(now, {START, END})`; build the model (today, hour, minute from `station_local_from_utc(now)`; `station_weather_build(&cache, now, next.last_of_day, CONFIG_STATION_PLACE, …)`; indoor unavailable (plan 3); power external; all holidays; no birthdays until plan 4); `station_screen_draw`; `hichi_display_update(frame, size, NULL, &outcome)`.
5. Deep sleep for `next.wake_utc - time(NULL)` seconds, at least 60.

Log lines (one per step, no SSID/password): `wifi: connected in N ms` / `wifi: failed (<err>)`, `time: synced` / `time: sync failed (<err>)`, `weather: fetched N bytes` / `weather: fetch failed (<err>)` / `weather: reply rejected`, `display: <outcome> in N ms`, `sleep: next wake HH:MM (N s)`.

- [ ] **Step 1: Write `station_main.c`** as above (it no longer uses `station_sample_model`; the sample stays for the host renders).

- [ ] **Step 2: Build** — Expected: no warnings.

- [ ] **Step 3: Run the host suite** — Expected: all pass.

- [ ] **Step 4: Update `prototype/station/README.md`:** what the app now does, how the owner sets Wi-Fi and place with `idf.py menuconfig` (menu "Station settings"), that the values stay in the git-ignored `sdkconfig`, and the log lines.

- [ ] **Step 5: Commit** with message "Run the station on an hourly wake cycle"; tick roadmap Plan 2 items 1, 5, 6, 7 and 8.

---

### Task 7: Hardware run

**Files:**
- Modify after the run: `prototype/station/README.md`, `HANDOFF.md` (§1 milestone row, §7), `docs/superpowers/plans/2026-12-01-station-roadmap.md`

- [ ] **Step 1: The owner enters the settings.** Ask the owner to run `idf.py menuconfig` in `prototype/station` (PowerShell with the v6.1 profile) and fill in "Station settings": Wi-Fi name and password, place and coordinates. The agent does not see or handle the password. Rebuild afterwards.

- [ ] **Step 2: Ask the owner for approval to flash**, app-only, to the original unit on COM4. Do not continue without an explicit yes for this run. With approval: `esptool --chip esp32c3 -p COM4 --after watchdog-reset write-flash 0x10000 build/hichi_station.bin`.

- [ ] **Step 3: Capture the log across deep sleeps** with a pyserial script that holds DTR/RTS low and reopens COM4 after each sleep (native USB disappears while the chip sleeps). Keep it running for at least two hourly wakes. Expected: the first wake logs `wifi: connected`, `time: synced`, `weather: fetched … bytes`, `display: refreshed`, `sleep: next wake HH:00`; the next wake comes at that hour (within about a minute) and does not sync the time again the same day.

- [ ] **Step 4: Wi-Fi-off wake.** Ask the owner to switch the router's Wi-Fi off across one wake. Expected: `wifi: failed (…)`, the screen still refreshes with the new time and the earlier forecast, the next wake is scheduled normally.

- [ ] **Step 5: Overnight.** The next morning, ask the owner what the screen showed overnight and whether the 06:00 update happened. Expected (owner report): the 23:00 screen shows "Tomorrow" with tomorrow's forecast; the next update is at 06:00.

- [ ] **Step 6: Record** the results with evidence labels (hardware test, owner report): connect, sync and fetch times, refresh time, wake accuracy, Wi-Fi-off and overnight behaviour, in `prototype/station/README.md` and `HANDOFF.md`; tick roadmap Plan 2 item 9. Commit with message "Record the station's hourly run on hardware".
