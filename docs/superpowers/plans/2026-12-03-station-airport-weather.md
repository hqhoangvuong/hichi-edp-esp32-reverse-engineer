# Airport Weather Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Show temperature, rain, drizzle, thunderstorm and fog from a nearby airport's METAR report, for an airport code set on the phone setup page.

**Architecture:** A new plain-C unit in `prototype/components/hichi_station` builds the request, parses the reply and merges it into the Open-Meteo forecast before that is cached, so the cache, the 2-hour stale rule and the screen code do not change. The airport code is a new saved setting (record version 2). `prototype/station` makes one more HTTPS request per wake with the existing `weather_fetch()`.

**Tech Stack:** C11, jsmn v1.1.0 (already in the tree), ESP-IDF 6.1, GNU make + gcc in WSL `archlinux`.

**Spec:** `docs/superpowers/specs/2026-12-03-airport-weather-design.md`

## Global Constraints

- The Global Constraints of station plans 1–4 still hold: plain-C `hichi_station`, app-only flashing with the owner's approval for each run, no new panel commands, commit style.
- "No new library: the existing jsmn parser and `weather_fetch()` are used." The panel driver and its evidence JSON are not touched.
- "at most 90 minutes old and at most 5 minutes in the future".
- "four letters (ICAO code) or empty; default empty. Lower case is accepted and stored in upper case".
- "Version 1 is rejected"; no migration. Largest record 760 bytes, limit `STATION_SETTINGS_BLOB_MAX` = 800.
- Request only "After a successful Open-Meteo download and only when an airport is set".
- The log "names no place other than the airport code".
- Work on branch `station-airport-weather`, created from `main`. Leave the owner's uncommitted `.vscode/settings.json` alone.
- Host tests run in WSL `archlinux`, which has no `node`: `/tmp/nodeshim/node` must be an executable script that runs `exec "/mnt/c/Program Files/nodejs/node.exe" "$@"`. The command, from Git Bash, is called **T** below:

```sh
MSYS_NO_PATHCONV=1 wsl.exe -d archlinux --cd /mnt/c/Users/vuong/Desktop/edp-esp32-reverse-engineer -e sh -c 'PATH=/tmp/nodeshim:$PATH make -C prototype/host_test test'
```

## Review Focus

1. **Phone keyboards** type "Vvts " (capital first letter, trailing space): accepted as `VVTS`. Test: Task 2 `test_airport`.
2. **A code nobody uses, or a web page instead of data:** the server answers `[]` or HTML with status 200; Open-Meteo's values stand. Test: Task 1 `test_parse_rejects`.
3. **Real weather groups** beyond `-RA` (`+TSRA BR`, `VCSH`, `RERA`, `-DZRA`, `BCFG`): each maps as the spec's table says. Test: Task 1 `test_sky`.
4. **Values of the wrong type** (`"temp":null`, `"obsTime":"x"`, `"wxString":null`): no crash; the first two reject the report, the last means no weather. Test: Task 1 `test_parse_rejects`, `test_parse_dry`.
5. **A forecast whose first day is not today:** only today's high and low are widened. Test: Task 1 `test_apply_widens_today`.

---

### Task 1: Report parsing and merging

**Files:**
- Create: `prototype/components/hichi_station/json_doc.h`, `json_doc.c`, `metar.c`, `include/station_metar.h`; `prototype/host_test/test_station_metar.c`, `prototype/host_test/fixtures/metar_vvts.json`, `prototype/host_test/fixtures/metar_vvts_tsra.json`
- Modify: `prototype/components/hichi_station/forecast.c` (the JSON helpers move out), `prototype/host_test/Makefile` (`STATION_TESTS`)

**Interfaces:**
- Consumes: `station_forecast_t`, `station_sky_t`, `station_local_from_utc()`, `station_date_equal()`.
- Produces:

```c
// json_doc.h, private to the component
typedef struct { const char *json; const jsmntok_t *tok; int count; } json_doc_t;
bool json_doc_parse(json_doc_t *d, jsmntok_t *tokens, unsigned max, const char *json, size_t len);
bool json_token_is(const json_doc_t *d, int i, const char *text);
int json_member(const json_doc_t *d, int obj, const char *key);      // -1: absent
int json_element(const json_doc_t *d, int arr, int index);           // -1: absent
bool json_is_null(const json_doc_t *d, int i);
bool json_number(const json_doc_t *d, int i, double *value);
bool json_temperature(const json_doc_t *d, int i, int8_t *out);      // -60..60, rounded

// include/station_metar.h
enum { STATION_METAR_MAX_AGE_S = 90 * 60, STATION_METAR_MAX_FUTURE_S = 5 * 60 };
typedef struct {
    int64_t observed_utc;
    int8_t temp_c;
    bool has_sky;       // the report has thunder, rain, drizzle or fog
    station_sky_t sky;  // only with has_sky
} station_metar_t;
bool station_metar_airport_ok(const char *code);  // exactly four letters A-Z
bool station_metar_url(const char *airport, char *out, size_t size);
// False when wx names nothing that counts; out is then untouched.
bool station_metar_sky(const char *wx, size_t len, station_sky_t *out);
// False for anything but a usable report of that airport; out is then untouched.
bool station_metar_parse(const char *json, size_t len, const char *airport, int64_t now_utc,
                         station_metar_t *out);
void station_metar_apply(const station_metar_t *m, int64_t now_utc, station_forecast_t *f);
```

- [ ] **Step 1: Create the branch and commit the design and this plan**

```bash
git checkout -b station-airport-weather main
git add docs/superpowers/specs/2026-12-03-airport-weather-design.md docs/superpowers/plans/2026-12-03-station-airport-weather.md
git commit -m "Plan the airport weather"
```

- [ ] **Step 2: Run T for a baseline.** Expected: every station test prints "all checks passed" and `make` exits 0. If not, stop and report.

- [ ] **Step 3: Move the JSON helpers** out of `forecast.c` into `json_doc.{h,c}` with the names above (`skip` stays static in `json_doc.c`; `temperature` becomes `json_temperature`). No behaviour change. `json_doc.c` is the only file with jsmn's code (`JSMN_STATIC`, jsmn included before its own header); `json_doc.h` includes jsmn with `JSMN_HEADER`; both define `JSMN_STRICT`. Run T. Expected: as in Step 2.

- [ ] **Step 4: Commit**

```bash
git add prototype/components/hichi_station
git commit -m "Share the JSON helpers of the station"
```

- [ ] **Step 5: Create the fixtures**, recorded from aviationweather.gov on 2026-12-02 (public data).

`metar_vvts.json`:

```json
[{"icaoId":"VVTS","receiptTime":"2026-12-02T18:05:52.562Z","obsTime":1796234400,"reportTime":"2026-12-02T18:00:00.000Z","temp":27,"dewp":26,"wdir":"VRB","wspd":2,"visib":4.97,"altim":1013,"qcField":16,"metarType":"METAR","rawOb":"METAR VVTS 021800Z VRB02KT 8000 NSC 27/26 Q1013 NOSIG","lat":10.817,"lon":106.667,"elev":10,"name":"Ho Chi Minh/Nhat Intl, 23, VN","cover":"CLR","clouds":[],"fltCat":"MVFR"}]
```

`metar_vvts_tsra.json`:

```json
[{"icaoId":"VVTS","receiptTime":"2026-12-01T10:35:35.983Z","obsTime":1796121000,"reportTime":"2026-12-01T10:30:00.000Z","temp":31,"dewp":26,"wdir":180,"wspd":11,"visib":4.97,"altim":1012,"qcField":16,"wxString":"-TSRA","metarType":"METAR","rawOb":"METAR VVTS 011030Z 18011KT 150V210 8000 -TSRA SCT020 FEW023CB BKN055 31/26 Q1012 NOSIG","lat":10.817,"lon":106.667,"elev":10,"name":"Ho Chi Minh/Nhat Intl, 23, VN","cover":"BKN","clouds":[{"cover":"SCT","base":2000},{"cover":"FEW","base":2300},{"cover":"BKN","base":5500}],"fltCat":"MVFR"}]
```

- [ ] **Step 6: Write the failing tests** in `test_station_metar.c` (same frame as `test_station_forecast.c`, with its own `read_fixture` and `replaced`), and add `test_station_metar` to `STATION_TESTS`. `T0` = 1796234400 and `T1` = 1796121000 are the two `obsTime` values.

`test_url`: for `"VVTS"` exactly `https://aviationweather.gov/api/data/metar?ids=VVTS&format=json`; false for `""`, `"VVT"`, `"VVTSX"`, `"vvts"`, `"VV&S"`, `"VVT1"`, and for `"VVTS"` with a 32-byte buffer. `station_metar_airport_ok` gives the same answers for the codes.

`test_sky`:

```c
const struct { const char *wx; int sky; } cases[] = {  // -1: nothing that counts
    {"-RA", STATION_SKY_RAIN}, {"+TSRA BR", STATION_SKY_THUNDER}, {"-TSRA", STATION_SKY_THUNDER},
    {"VCTS", STATION_SKY_THUNDER}, {"FG VCTS", STATION_SKY_THUNDER}, {"-SHRA", STATION_SKY_RAIN},
    {"SH", STATION_SKY_RAIN}, {"DZ", STATION_SKY_DRIZZLE}, {"-DZRA", STATION_SKY_RAIN},
    {"DZ FG", STATION_SKY_DRIZZLE}, {"FG", STATION_SKY_FOG}, {"VCSH", -1}, {"VCFG", -1},
    {"RERA", -1}, {"RETS", -1}, {"MIFG", -1}, {"BCFG", -1}, {"PRFG", -1}, {"BR", -1}, {"HZ", -1},
    {"", -1}, {"X", -1},
};
```

`test_parse`: the TSRA fixture at `T1 + 600` gives `observed_utc` T1, `temp_c` 31, `has_sky`, `STATION_SKY_THUNDER`. Also accepted at `T1 + 5400` and at `T1 - 300`.

`test_parse_dry`: the other fixture at `T0 + 600` gives 27 and `!has_sky`; with `"temp":27` replaced by `"temp":26.5` it gives 27; with `"qcField":16,` replaced by `"qcField":16,"wxString":null,` it gives `!has_sky`.

`test_parse_rejects` (out untouched, as `expect_rejected` in `test_station_forecast.c`), all on the dry fixture: at `T0 + 5401`; at `T0 - 301`; for airport `"VVNB"`. At `T0 + 600`: `[]`, `{}`, an empty body, `<html></html>`, the fixture cut at 100 bytes; `"temp":27` replaced by `"temp":null`, `"temp":"27"`, `"temp":200` and `"tamp":27`; `"obsTime":1796234400` replaced by `"obsTime":"x"` and `"obstime":1796234400`.

`test_apply_sky`: a forecast with `day[0]` = 2026-12-03 (T0 is 01:00 local on that day), high 34, low 25, `temp_c` 26, and a report of 27:

| Report | `sky_now` before | after |
|---|---|---|
| has_sky, Rain | Clear | Rain |
| no sky | Clear, Partly cloudy, Cloudy | unchanged |
| no sky | Drizzle, Rain, Fog, Thunder | Cloudy |

In all of them `temp_c` becomes 27; `sky[0]`, `sky[1]` and `rain_pct` do not change.

`test_apply_widens_today`: a report of 36 makes `high_c[0]` 36 and leaves `low_c[0]`, `high_c[1]` and `low_c[1]`; 23 changes `low_c[0]` only, to 23; 30 changes none. With `day[0]` = 2026-12-02 and `day[1]` = 2026-12-03, 36 changes `high_c[1]` only; with neither day today it changes none.

- [ ] **Step 7: Run T.** Expected: FAIL, `station_metar.h: No such file or directory`.

- [ ] **Step 8: Implement `metar.c` and `station_metar.h`.** `station_metar_sky`: split on spaces, drop a leading `+` or `-`, ignore tokens starting `RE`, ignore tokens starting `VC` except `VCTS`, and read the rest in letter pairs; a pair `MI`, `BC` or `PR` cancels that token's `FG`; the strongest result of all tokens wins (thunder, rain, drizzle, fog). 128 tokens, as in `forecast.c`.

- [ ] **Step 9: Run T.** Expected: `test_station_metar: all checks passed`, and everything else as in Step 2.

- [ ] **Step 10: Commit**

```bash
git add prototype/components/hichi_station prototype/host_test
git commit -m "Read airport reports and merge them into the forecast"
```

### Task 2: The airport setting

**Files:**
- Modify: `prototype/components/hichi_station/include/station_settings.h`, `settings.c`, `include/station_setup_form.h`, `setup_form.c`, `setup_page.c`
- Test: `prototype/host_test/test_station_settings.c`, `test_station_setup_form.c`, `test_station_setup_page.c`

**Interfaces:**
- Consumes: `station_metar_airport_ok()` (Task 1).
- Produces: `char airport[5];` in `station_settings_t` after `longitude` ("" = off); `char airport[16];` in `station_setup_values_t`; form key `airport`.

- [ ] **Step 1: Write the failing tests**

`test_station_settings.c`: `full_settings()` sets `airport` to `"VVTS"` and `same()` compares it; `test_default` expects `""`; `test_largest_fits` expects `len` 760. In `test_check`: OK for `""` and `"VVTS"`; BAD for `"VVT"`, `"vvts"`, `"VV1S"`, and for five bytes without a NUL. In `test_decode_rejects` the rejected versions are 0, 1 and 3, and the restored one is 2. New:

```c
// The record of plan 4's app: version 1, without the airport.
static void test_decode_rejects_version_1(void)
{
    station_settings_t s = full_settings();
    s.airport[0] = '\0';
    uint8_t blob[STATION_SETTINGS_BLOB_MAX];
    size_t len = station_settings_encode(&s, blob, sizeof(blob));
    const size_t at = 1 + 5 + strlen(s.ssid) + strlen(s.password) + strlen(s.place) +
                      strlen(s.latitude) + strlen(s.longitude);
    CHECK_EQ_INT(blob[at], 0);  // the airport's length byte
    memmove(blob + at, blob + at + 1, len - at - 1);
    --len;
    blob[0] = 1;
    expect_rejected(blob, len, __LINE__);
}
```

`test_station_setup_form.c`, new `test_airport` on a body that is otherwise valid: `airport=VVTS`, `vvts`, `Vvts+` and `+vvts` all store `"VVTS"`; an empty value and a single `+` store `""`; a missing key keeps the current value; `VVT`, `VVTSX`, `VV1S`, `%00`, `VV+S` and a 100-byte value give an error containing `"Airport"`. `test_values_from_form` expects a typed `airport=vv` back as `"vv"`; `test_values_from_settings` expects `""` by default and `"VVTS"` for saved `"VVTS"`.

`test_station_setup_page.c`: add `"airport"` to the key list of `post_page`; `sample()` sets `"VVTS"`; `test_round_trip` also runs with it empty; `test_lists` expects the label `Airport code for current weather, e.g. VVTS (empty: off)`.

- [ ] **Step 2: Run T.** Expected: FAIL, `no member named 'airport'`.

- [ ] **Step 3: Implement.** `VERSION` = 2; the airport is encoded with `put_text` right after the longitude. Check message and form error: `Airport: four letters, for example VVTS, or empty.` The form trims spaces at both ends and turns a–z into A–Z. The page field comes after the longitude, with the label above and `maxlength="8" autocapitalize="characters"`. Update the comments that give the 755-byte size and the list of form keys.

- [ ] **Step 4: Run T.** Expected: all tests pass.

- [ ] **Step 5: Commit**

```bash
git add prototype/components/hichi_station prototype/host_test
git commit -m "Set the airport on the setup page"
```

### Task 3: The second request, and the docs

**Files:**
- Modify: `prototype/station/main/station_main.c` (`fetch_weather`), `prototype/station/README.md`, `docs/superpowers/specs/2026-12-01-weather-calendar-firmware-design.md` (5.6, 5.7), `docs/superpowers/plans/2026-12-01-station-roadmap.md`, `HANDOFF.md` (§1, §7)

**Interfaces:**
- Consumes: `station_metar_url/parse/apply`, `s_settings.airport`, `weather_fetch()`.

- [ ] **Step 1: Implement** `static void apply_airport(int64_t now, station_forecast_t *forecast)` in `station_main.c`, called from `fetch_weather` after `station_forecast_parse` succeeded and before `s_cache` is set. It returns at once when the airport is empty, reuses `s_body` and `HTTP_TIMEOUT_MS`, and logs exactly one of:

```
airport: VVTS 27 C, report 12 min old
airport: fetch failed (ESP_FAIL)
airport: report rejected
```

- [ ] **Step 2: Build** (Windows PowerShell):

```powershell
. 'C:/Espressif/tools/Microsoft.v6.1.PowerShell_profile.ps1'
Set-Location prototype/station
idf.py --no-ccache build
```

Expected: no warnings in the project's own files, and the image is below 0x1E0000 bytes.

- [ ] **Step 3: Update the docs.** `README.md`: step 3 of the cycle, the setup-page list, Settings (version 2; a record of version 1 is refused and setup opens), and the three log lines. Main design 5.6 and 5.7: one sentence each, pointing to the new design; 5.6's one request an hour becomes up to two. Roadmap: a section "Airport weather" with these four tasks. `HANDOFF.md` §1 and §7: code done, not run on hardware.

- [ ] **Step 4: Run T.** Expected: all tests pass. Tick the steps here.

- [ ] **Step 5: Commit**

```bash
git add prototype/station/main/station_main.c prototype/station/README.md docs HANDOFF.md
git commit -m "Use the airport's report for the current weather"
```

### Task 4: Hardware run [owner approval]

Nothing in this task starts without the owner's yes for this run. It is app-only: bootloader, partition table and NVS stay. The new app refuses the saved version 1 record, so the owner re-enters everything.

- [ ] **Step 1: Read-only checks:** same chip on COM4, stock partition table at 0x8000 (as in the plan 4 run). Expected: both as recorded in `prototype/station/README.md`; otherwise stop.
- [ ] **Step 2: Flash** from `prototype/station`: `esptool --chip esp32c3 -p COM4 --after watchdog-reset write-flash 0x10000 build/hichi_station.bin`. Expected: hash verified.
- [ ] **Step 3: First boot.** Expected log: `settings: using the defaults (ESP_ERR_INVALID_STATE)` and `setup: access point up`. The owner enters the settings with airport `vvts`.
- [ ] **Step 4: One wake with the airport.** Expected log: `airport: VVTS N C, report N min old`, then a refresh. The owner compares the screen's temperature with the current VVTS report.
- [ ] **Step 5: One wake without it.** Long press, empty the airport field, save. Expected: no `airport:` line and a normal refresh. Then the owner sets `VVTS` again.
- [ ] **Step 6: Record the results** in `prototype/station/README.md`, the roadmap and `HANDOFF.md`, listing anything skipped as unverified, and commit: `git commit -m "Record the airport weather hardware run"`.
