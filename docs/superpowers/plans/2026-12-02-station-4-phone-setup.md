# Weather and Calendar Station, Plan 4: Setup from a Phone Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Set the station up from a phone: on first boot or after holding the button, the e-paper shows a Wi-Fi name, password and address, and a page at that address takes Wi-Fi, place, hours, holidays, birthdays and the temperature offset.

**Architecture:** Everything that decides or parses is plain C in `prototype/components/hichi_station` and host-tested: the settings and their saved form, the posted form, the HTML page, the setup screen, the random credentials, the DNS reply and the button decision. `prototype/station` adds three thin ESP-IDF files: settings in NVS, the access point with its web and DNS servers, and the button wake. Settings replace the Wi-Fi and place options in `menuconfig`, so the app image no longer contains the owner's password.

**Tech Stack:** C11, ESP-IDF 6.1 (`esp_wifi` soft AP, `esp_http_server`, lwIP sockets, `nvs`, `esp_sleep_enable_gpio_wakeup_on_hp_periph_powerdown`), GNU make + gcc in WSL `archlinux`.

**Spec:** `docs/superpowers/specs/2026-12-01-weather-calendar-firmware-design.md` (sections 4, 5.5, 5.7, 5.10, 5.11). Roadmap: `docs/superpowers/plans/2026-12-01-station-roadmap.md` (Plan 4).

## Global Constraints

- The Global Constraints of Plans 1–3 still hold (ESP-IDF 6.1, app-only flashing with owner approval per run, no new panel commands, plain-C `hichi_station`, host-test and build commands, commit style).
- "Setup mode starts a Wi-Fi access point with a random WPA2 password"; "Changes are sent with POST, never GET"; "Setup mode ends after saving or after 10 minutes"; "Settings live in a new NVS namespace. The Wi-Fi password is never logged or shown" (5.7). It is never put in the page either.
- "Never read, log or reuse the stock firmware's NVS keys" (4). Namespace `station`, key `cfg`. NVS is never erased. No eFuse, encryption or partition change.
- Long press ≥ 3 s opens setup; a short press refreshes now (5.7).
- Birthdays: up to 30, "name (short, it must fit a cell) and day/month (year optional)"; 29 February allowed (5.5).
- "Setup offers a list of major Vietnamese cities and a custom latitude/longitude" (5.6). "a build-time option to force setup" (5.7).
- User-visible screen text goes in `screen_text.c`. The page is in English.

## Device facts

| Fact | Source |
|---|---|
| GPIO0–5 can wake the C3 from deep sleep, by level: `esp_sleep_enable_gpio_wakeup_on_hp_periph_powerdown(mask, ESP_GPIO_WAKEUP_GPIO_LOW)`; the cause is `ESP_SLEEP_WAKEUP_GPIO` | ESP-IDF 6.1 `esp_sleep.h`, `soc_caps.h` |
| Strapping latches sample at Chip Reset and hold until power-down. GPIO2 "actually does not determine SPI Boot and Joint Download Boot mode, but it is recommended to pull this pin up due to glitches" | ESP32-C3 Series Datasheet v2.5, pp. 30–31 |
| Button: GPIO2, active low, 4.7 kΩ pull-up on the board | `HANDOFF.md` §3 (hardware test) |
| DHCP option 114 (`ESP_NETIF_CAPTIVEPORTAL_URI`) and a redirect with a body for unknown paths make phones open the page | ESP-IDF example `captive_portal` (CC0) |
| NVS holds 163 live stock entries of about 504 usable; this plan's blob needs about 30 | analysis of `firmware.bin` in Plan 2's ledger (2026-12-02) |

**Decisions this plan makes**

- The Wi-Fi, place, coordinate, hour and offset options leave `Kconfig.projbuild`; `STATION_BUS_SOAK_READS` stays and `STATION_FORCE_SETUP` is added. After flashing, the device has no saved settings, so the first boot opens setup. The owner's old `sdkconfig` lines are then unused.
- Without Wi-Fi settings the station still draws the calendar when the DS3231 has the time. Setup that times out returns to the normal cycle; it does not reopen until a long press or a reset.
- With Wi-Fi not set up and the clock unknown, the next wake is in 1 hour instead of 2 minutes: nothing can change until somebody presses the button.
- Birthdays are one text box, one per line: `DD/MM Name` or `DD/MM/YYYY Name`.
- Password field: empty keeps the saved password if the network name is unchanged; a changed name needs a password or the "no password" box.
- The page has no login of its own: the random WPA2 password is the gate, and the network exists for at most 10 minutes. At most two phones.
- Cities are from Open-Meteo's geocoder (2026-12-02), in the table of Task 1.
- After the review (2026-12-03): the page shows the place empty when it is the city's name, so that changing the city changes the name; an error page shows the fields exactly as typed; the panel's 0–40 °C limit uses the sensor's own reading, not the corrected one, so that a mistyped offset cannot freeze the screen (this replaces Plan 3's "applied to the display and the gate").

## Review Focus

1. **Wrong network or password saved:** the calendar must keep working from the DS3231, and a long press must reopen setup with everything else filled in. Tests: Task 2 `test_keeps_unchanged_fields`; Task 8 Step 5.
2. **Button held too long, or stuck low:** no wake loop and no accidental setup. Task 7 waits up to 10 s for the release and otherwise sleeps on the timer alone. Task 8 Step 3.
3. **Hostile or broken form data** (too long, bad escapes, control characters, HTML, repeated keys): rejected with a message or escaped, never stored raw. Tests: Task 2 `test_rejects`, Task 3 `test_escapes`.
4. **Corrupt, old or foreign saved data, or NVS that cannot be read or written:** defaults and setup, no crash; a failed save says so on the page. Tests: Task 1 `test_decode_rejects`; Task 8 Step 6.
5. **Secrets:** the saved password appears in no page, log or screen; the access-point password only on the e-paper. Tests: Task 3 `test_no_password`; Task 8 Step 2.

---

### Task 1: Settings and their saved form

**Files:**
- Create: `prototype/components/hichi_station/include/station_settings.h`, `prototype/components/hichi_station/settings.c`, `prototype/host_test/test_station_settings.c`
- Modify: `prototype/host_test/Makefile` (`STATION_TESTS`)

**Interfaces:**
- Consumes: `station_birthday_t`, `STATION_NAME_MAX`, `STATION_HOLIDAYS_ALL` (`station_events.h`), `station_days_in_month`, `station_forecast_url` (accepts the coordinates).
- Produces:

```c
enum { STATION_BIRTHDAYS_MAX = 30, STATION_SETTINGS_BLOB_MAX = 800 };
typedef struct {
    char ssid[33], password[64], place[24], latitude[12], longitude[12];
    uint8_t start_hour, end_hour;
    int16_t temp_offset_c10;
    uint32_t holiday_mask;
    uint8_t birthday_count;
    station_birthday_t birthdays[STATION_BIRTHDAYS_MAX];
} station_settings_t;
typedef struct { const char *name, *latitude, *longitude; } station_city_t;

void station_settings_default(station_settings_t *s);   // ssid "", Hanoi, 6-23, offset 0, all holidays
bool station_settings_configured(const station_settings_t *s);  // ssid not empty
// NULL when valid, else a short English message naming the field.
const char *station_settings_check(const station_settings_t *s);
// Versioned, explicit layout. 0 when out is too small.
size_t station_settings_encode(const station_settings_t *s, uint8_t *out, size_t size);
// False and out untouched for another version, a wrong length or an invalid field.
bool station_settings_decode(const uint8_t *data, size_t len, station_settings_t *out);
const station_city_t *station_cities(size_t *count);
```

Encoding: version byte 1; each string as a length byte and its bytes (ssid, password, place, latitude, longitude); start and end hour; offset int16 LE; mask uint32 LE; birthday count; each birthday as name (length byte and bytes), month, day, year uint16 LE. The data must be used up exactly.

Limits checked: ssid 0–32 bytes; password empty or 8–63; place 1–23; all text valid UTF-8 without control characters; `station_forecast_url` accepts the coordinates and they lie in ±90 / ±180; start < end ≤ 23; offset −100…100; mask within `STATION_HOLIDAYS_ALL`; each birthday a name of 1–15 bytes, a real day for its month (29 February allowed), year 0 or 1900–2100.

Cities (name, latitude, longitude): Hanoi 21.0245 105.8412; Ho Chi Minh City 10.8230 106.6296; Da Nang 16.0678 108.2208; Hai Phong 20.8648 106.6834; Can Tho 10.0371 105.7883; Hue 16.4619 107.5955; Nha Trang 12.2451 109.1943; Da Lat 11.9465 108.4419; Vinh 18.6734 105.6923; Buon Ma Thuot 12.6675 108.0378; Vung Tau 10.3460 107.0843; Ha Long 20.9505 107.0734; Thai Nguyen 21.5942 105.8482; Bien Hoa 10.9447 106.8243; Phan Thiet 10.9289 108.1021; Pleiku 13.9833 108.0000; Thanh Hoa 19.8000 105.7667; Nam Dinh 20.4339 106.1773.

- [ ] **Step 1: Write the failing tests:** `test_default` (valid, not configured); `test_round_trip` (all fields, 30 birthdays with 15-byte Vietnamese names, ≤ `STATION_SETTINGS_BLOB_MAX`; a buffer one byte short gives 0); `test_check` (each limit above, just inside and just outside); `test_decode_rejects` (empty; version 0 and 2; every truncation of a valid blob; one extra byte; a string length past the end; birthday count 31; an invalid field; each leaves `out` untouched); `test_cities` (18, every one passes `station_settings_check` as a place with its coordinates).
- [ ] **Step 2: Run to verify they fail.** `HT make -C prototype/host_test build/test_station_settings` — Expected: `station_settings.h: No such file or directory`.
- [ ] **Step 3: Implement `settings.c`.**
- [ ] **Step 4: Run to verify they pass.** Expected: `all checks passed`.
- [ ] **Step 5: Commit** "Add station settings"; tick roadmap Plan 4 item 1 when Task 6 is done (this is its plain-C half).

---

### Task 2: The posted form

**Files:** Create `prototype/components/hichi_station/include/station_setup_form.h`, `setup_form.c`, `prototype/host_test/test_station_setup_form.c`; modify the Makefile.

**Interfaces:**
- Consumes: Task 1.
- Produces:

```c
enum { STATION_FORM_MAX = 8192 };  // longer bodies are refused by the server
// Parses application/x-www-form-urlencoded over a copy of current. True: *out
// is valid. False: error holds a short message and *out is untouched.
bool station_setup_form_apply(const char *body, size_t len, const station_settings_t *current,
                              station_settings_t *out, char *error, size_t error_size);
```

Keys: `ssid`, `password`, `open` (=1), `city` (table index or `custom`), `place`, `lat`, `lon`, `start`, `end`, `offset` (degrees with at most one decimal, e.g. `-1.2`), `h0`…`h14` (=1 when on; absent = off), `birthdays`. A city index fills latitude and longitude, and the place when it is empty; `custom` takes `lat`, `lon` and `place`. Unknown keys are ignored; of repeated keys the first counts. Password rules as in *Decisions*; with `open`, the password becomes empty.

- [ ] **Step 1: Write the failing tests:** `test_full_form` (every key, `+` and `%C3%A0` decoded); `test_keeps_unchanged_fields` (empty password with the same ssid keeps the saved one); `test_password_rules` (new ssid and empty password → error; with `open=1` → empty; 7 and 64 bytes → error); `test_birthdays` (three lines with `\r\n`, a blank line, a year, 29/02; line 2 `31/04 X` → error naming line 2; 31 lines → error; a 16-byte name → error); `test_offset` (`-1.2` → −12; `1,5`, `1.23` and `11` → errors); `test_rejects` (`%zz`, `%0`, `%00`, a control character, a 300-byte ssid, an empty body, invalid UTF-8; each leaves `out` untouched with a non-empty error); `test_repeated_key`.
- [ ] **Step 2: Run to verify they fail** (header missing).
- [ ] **Step 3: Implement `setup_form.c`;** finish with `station_settings_check`.
- [ ] **Step 4: Run to verify they pass,** then the whole suite.
- [ ] **Step 5: Commit** "Parse the setup form".

---

### Task 3: The setup page

**Files:** Create `prototype/components/hichi_station/include/station_setup_page.h`, `setup_page.c`, `prototype/host_test/test_station_setup_page.c`; modify the Makefile and `render_station.c` (write `build/setup_page.html`).

**Interfaces:**
- Consumes: Tasks 1–2; `station_holiday_full_name`.
- Produces:

```c
enum { STATION_PAGE_MAX = 16384 };
// Whole HTML document; error may be NULL. Returns the length, 0 when it does not fit.
size_t station_setup_page_render(const station_settings_t *s, const char *error, char *out, size_t size);
size_t station_setup_saved_render(char *out, size_t size);  // "Saved. The station restarts."
```

One `<form method="post" action="/save">`, no scripts and no external resources, `<meta name="viewport">`, inputs with the Task 2 names, the current values filled in, all 18 cities plus "Custom", 15 holiday boxes, the birthdays one per line. The password input is always empty.

- [ ] **Step 1: Write the failing tests:** `test_round_trip` (a page's values, posted back, give the same settings); `test_escapes` (`<b>&"'` in ssid, place, a birthday name and the error appear only escaped); `test_no_password` (the saved password is nowhere in the page); `test_error_shown`; `test_fits` (30 birthdays with 15-byte names that all need escaping fit in `STATION_PAGE_MAX`; a smaller buffer gives 0).
- [ ] **Step 2: Run to verify they fail** (header missing).
- [ ] **Step 3: Implement `setup_page.c`.**
- [ ] **Step 4: Run to verify they pass,** then the whole suite and `HT make -C prototype/host_test demo`; open `build/setup_page.html` in a browser at phone width.
- [ ] **Step 5: Commit** "Add the setup page".

---

### Task 4: Setup screen and random credentials

**Files:** Create `prototype/components/hichi_station/include/station_setup_screen.h`, `setup_screen.c`, `prototype/host_test/test_station_setup_screen.c`; modify `screen_text.c`, `station_screen.h`, `screen_draw.c`, `test_station_screen.c`, `render_station.c`, the Makefile, and the one call in `prototype/station/main/station_main.c` (pass `true` until Task 6).

**Interfaces:**
- Produces:

```c
// ssid "Hichi-" + 4, password 10 characters, from "abcdefghjkmnpqrstuvwxyz23456789".
void station_setup_credentials(const uint8_t random[14], char ssid[11], char password[11]);
void station_setup_screen_draw(const char *ssid, const char *password, const char *address,
                               const station_power_t *power, uint8_t frame[HICHI_GFX_FRAME_BYTES]);
// Changed: configured selects the second pair of lines.
void station_clock_not_set_texts(bool configured, const char **title, const char **line1, const char **line2);
void station_clock_not_set_draw(bool configured, const station_power_t *power, uint8_t frame[HICHI_GFX_FRAME_BYTES]);
```

Screen texts (exact): title `"Set up the station"`; `"1. Join this Wi-Fi on your phone:"`; `"2. Then open:"`; `"This network closes after 10 minutes."`. Clock not set, not configured: `"Wi-Fi is not set up."`, `"Hold the button for 3 seconds to set up."`; configured: the existing two lines.

- [ ] **Step 1: Write the failing tests:** `test_credentials` (14 zero bytes → `Hichi-aaaa`, `aaaaaaaaaa`; bytes 30 and 31 → `9` and `a`; only alphabet characters); `test_setup_screen` (network, password and address draw black pixels; nothing outside 400 × 300; the widest password fits in bold 28 px between x 20 and 380); the two existing clock tests with `configured` true, and the new texts with false.
- [ ] **Step 2: Run to verify they fail.**
- [ ] **Step 3: Implement.** Network name and password in `hichi_font_sans_bold_28`, the rest in 12 and 20 px.
- [ ] **Step 4: Run to verify they pass,** then render `station_setup.bin` and look at it in `tools/epd-preview.html`.
- [ ] **Step 5: Commit** "Add the setup screen"; tick roadmap Plan 4 item 3 when Task 7 is done.

---

### Task 5: Button decision and DNS reply

**Files:** Create `include/station_button.h`, `include/station_dns.h`, `button.c`, `dns_reply.c` in `hichi_station`, `test_station_button.c`, `test_station_dns.c`; modify the Makefile.

**Interfaces:**
- Produces:

```c
typedef enum { STATION_BUTTON_NONE, STATION_BUTTON_SHORT, STATION_BUTTON_LONG } station_button_t;
enum { STATION_LONG_PRESS_MS = 3000 };
// held_ms counts from the app's start, with the button low since the wake.
station_button_t station_button_decide(bool woken_by_button, uint32_t held_ms);
// Answers an A question with address (network order bytes), TTL 0; other types
// get an empty answer. 0 for a malformed, truncated or non-query packet, or
// when out is too small.
size_t station_dns_reply(const uint8_t *query, size_t len, const uint8_t address[4], uint8_t *out, size_t size);
```

- [ ] **Step 1: Write the failing tests:** `test_decide` (not woken → NONE at any time; 0 and 2999 → SHORT; 3000 → LONG); `test_a_query` (a captured A query for `captive.apple.com` → same id, one answer, the address, question copied); `test_aaaa_query` (no answers, no error); `test_malformed` (every truncation; a response packet; two questions; a name with a length byte past the end; a compressed pointer; a 1-byte-too-small `out` → 0).
- [ ] **Step 2: Run to verify they fail.**
- [ ] **Step 3: Implement.**
- [ ] **Step 4: Run to verify they pass,** then the whole suite.
- [ ] **Step 5: Commit** "Add the button decision and DNS reply".

---

### Task 6: Settings in NVS and in the cycle

**Files:** Create `prototype/station/main/settings_store.h`, `settings_store.c`; modify `station_main.c`, `Kconfig.projbuild`, `CMakeLists.txt` (`nvs_flash`), `README.md`.

**Interfaces:**
- Produces:

```c
// ESP_OK with the saved settings; ESP_ERR_NOT_FOUND with defaults when none
// are saved; another error (NVS unusable, bad data) also leaves defaults.
esp_err_t settings_store_load(station_settings_t *out);
esp_err_t settings_store_save(const station_settings_t *s);  // commits, then reads back
```

- [ ] **Step 1: Write `settings_store.c`** (namespace `station`, key `cfg`, never erases). After a save log `settings: saved, N of M NVS entries free` (`nvs_get_stats`); log no setting values.
- [ ] **Step 2: Replace every `CONFIG_STATION_*` use** in `station_main.c` with the loaded settings (hours, place, coordinates, offset, holiday mask, birthdays, Wi-Fi), pass `configured` to the "Clock not set" screen, and use 3600 s as its retry when not configured. Delete the replaced options; add `STATION_FORCE_SETUP` (bool, default n).
- [ ] **Step 3: Build** — Expected: no compiler warnings.
- [ ] **Step 4: Check the image has no credentials.** One script reads the SSID and password from the owner's `sdkconfig` (never displayed, kept in memory only), then runs the first build of this task, then prints whether `hichi_station.bin` contains either — Expected: `False` for both.
- [ ] **Step 5: Run the host suite;** update `README.md` (settings, first boot, what replaces `menuconfig`).
- [ ] **Step 6: Commit** "Keep the station settings in NVS"; tick roadmap Plan 4 item 1.

---

### Task 7: Access point, page server and button wake

**Files:** Create `prototype/station/main/setup_portal.h`, `setup_portal.c`, `button_wake.h`, `button_wake.c`; modify `station_main.c`, `CMakeLists.txt` (`esp_http_server`), `README.md`.

**Interfaces:**
- Produces:

```c
// Runs the access point until the form is saved or timeout_s passes. The saved
// settings are already in NVS when it returns ESP_OK; ESP_ERR_TIMEOUT otherwise.
esp_err_t setup_portal_run(const char *ssid, const char *password, const station_settings_t *current,
                           int timeout_s);
// Call first in app_main: measures how long GPIO2 stays low, at most 3 s.
station_button_t button_wake_check(void);
void button_wake_arm(void);  // wait up to 10 s for a release, then enable the GPIO2 wake; skipped if still low
```

- [ ] **Step 1: Write `setup_portal.c`:** WPA2-PSK access point (channel 6, 2 clients), DHCP option 114, DNS task on port 53 answering with `station_dns_reply`, `esp_http_server` with stack 8192. `GET /` renders the page; `POST /save` (Content-Length ≤ `STATION_FORM_MAX`, else 413) applies the form, saves and answers with the saved page, or renders the page again with the error; a failed save shows `Saving failed` there; any other path gets a 303 to `/` with a short body. Log levels of `wifi`, `esp_netif_lwip` and `httpd*` at WARN, so no network name, password or phone MAC is logged; log only `setup: access point up`, `setup: saved`, `setup: timeout`. The portal sets `WIFI_STORAGE_RAM` and `nvs_enable = 0` like `wifi_link.c` and deinitialises everything before it returns.
- [ ] **Step 2: Write `button_wake.c`** with `gpio_config` (input, pull-up) and `esp_sleep_enable_gpio_wakeup_on_hp_periph_powerdown(1ULL << 2, ESP_GPIO_WAKEUP_GPIO_LOW)`.
- [ ] **Step 3: Change `app_main`:** `button_wake_check` first, then the 3 s USB delay, then settings. Open setup when not configured, on a long press, or with `STATION_FORCE_SETUP`; for that draw the setup screen (credentials from `esp_fill_random`), then `setup_portal_run(…, 600)`. After a save `esp_restart()`; after a timeout run the normal cycle. Every `sleep_for` first calls `button_wake_arm`. A short press runs the normal cycle at once (a GPIO wake skips the early-hour wait).
- [ ] **Step 4: Build** — Expected: no compiler warnings, image below 0x1E0000. **Run the host suite** — Expected: all pass.
- [ ] **Step 5: Update `README.md`:** how to open setup, the page, the button, the new log lines, and "do not hold the button while plugging in".
- [ ] **Step 6: Commit** "Set the station up from a phone"; tick roadmap Plan 4 items 2, 3, 4, 5 and 6.

---

### Task 8: Hardware run **[approval]**

**Files:** modify after the run: `prototype/station/README.md`, `HANDOFF.md` (§1, §7), the roadmap.

- [ ] **Step 1: Ask for approval to flash**, app-only at 0x10000, COM4, original unit, and wait for an explicit yes for this run. Read-only checks first: same chip, stock partition table, image hash.
- [ ] **Step 2: First boot:** Expected `settings: none`, the setup screen with a network, password and address, `setup: access point up`. Check the log for the owner's Wi-Fi name and password, the access-point password and MAC addresses: none may appear.
- [ ] **Step 3: Button:** press briefly: the screen updates and the log says `wake: cause=button`. Hold 3 s: setup. Hold it for 15 s: one wake, then setup, no loop. Press it during the night window.
- [ ] **Step 4: Owner, phone:** join the network; the page opens by itself or at `http://192.168.4.1`. Save real settings with two birthdays. Expected: `Saved`, a restart, then Wi-Fi, time, weather and the calendar with the birthdays.
- [ ] **Step 5: Owner, errors:** a bad line `31/04 X` above existing birthdays shows its line and all lines are still in the box; change only the city and check the place name on the calendar; open the page with two phones; hold the button for exactly 3 seconds and for 4; a wrong Wi-Fi password saves and the calendar still comes from the DS3231; a long press reopens setup with the other values kept.
- [ ] **Step 6: Persistence:** unplug for a minute; settings survive. Check `NVS entries free` before and after.
- [ ] **Step 7: Timeout:** open setup and wait 10 minutes: `setup: timeout`, the calendar returns, no reopening.
- [ ] **Step 8: Record** results with evidence labels, including what the owner skipped; tick roadmap Plan 4 item 7. Commit "Record the phone setup hardware run".
