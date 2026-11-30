# Recovered web interface and application behavior

Source: byte-exact HTML templates `hichi-control-panel.html` and `hichi-image-upload.html` and application strings. These describe the client-side contract; actual handler behavior, authentication and scheduling require disassembly or normal device testing. Do not execute untrusted original HTML outside an isolated/local environment if unnecessary.

## Web endpoints

| Path | Method observed in HTML | Purpose / qualification |
|---|---|---|
| / | Not established in template; likely GET | Main configuration page |
| /save | GET | Settings form, including Wi-Fi credentials and API key |
| /upload_ui | Navigation (GET) | Image upload page |
| /upload_img | POST multipart/form-data | Field `image`, filename `image.bin`, application/octet-stream blob |
| /delete_images | fetch default GET | Delete images; destructive, don't test without consent |
| /update | POST multipart/form-data | File field `update`, accepts `.bin`; destructive firmware operation |
| /generate_204 | Unknown | Likely captive portal response; verify handler |

Config form fields: `ssid`, `pass`, `loc`, `temp_offset` (0.1 step), `key`, `display_mode`, `sleep` (1–1440), `night_save` (checkbox value 1). `sleep` unit is presented as minutes in the UI; verify runtime conversion. `/config.json` string present, with keys `sleep_time`, `display_mode`, `location`, `temp_offset`, `night_save` nearby; exact serialization and credential storage locations need tracing. Default city string `Hanoi,VN`; preset Vietnamese cities and custom location. AP SSID string `EPD-Config`, IP string `192.168.4.1`. Hardcoded AP/password-like strings and apparent API key are present, intentionally omitted. Do not reuse them. In replacement, avoid GET for credential updates and deletion, implement authentication, use HTTPS for external requests and safe OTA verification. No claim is made about original server authentication.

| Mode value | UI label meaning |
|---:|---|
| 1 | Weather |
| 2 | Digital photo / combined |
| 3 | Lunar and Gregorian calendar |
| 4 | Modes 1 and 2 |
| 5 | Modes 2 and 3 |
| 6 | Modes 1 and 3 |
| 7 | All three |

Actual cycling policy, transition times and mixed layouts unknown. UI exposes night-saving mode and sleep interval. Binary strings indicate NTP hosts `time.nist.gov`, `pool.ntp.org`; OpenWeatherMap current weather and forecast HTTP URLs; fields for temp, humidity, wind speed, condition, icon, min/max temperatures; inside NTC and outside API display. Calendar strings include Vietnamese lunar terms. BLE is a chip capability, not an established app feature. App strings include `/img_`, `.bin` and image save log; file naming/indexing and size limits remain unverified. LittleFS is supported by strings and on-flash signature, but file inventory not yet recovered.

## Original image-upload contract (verified from JS)

- Width 400, height 300. Center crop to 4:3, draw on white canvas and resize to target dimensions.
- Nearest palette color by squared RGB distance. Optional Floyd–Steinberg or Atkinson error diffusion; check the original HTML for exact kernels and rounding behavior when implementing compatibility.
- Palette indices: black RGB(0,0,0)=0; white RGB(255,255,255)=1; yellow RGB(255,255,0)=2; red RGB(255,0,0)=3. This is the **web/storage format**, not proof of physical four-color support or native EPD encoding.
- Row-major, 100 bytes/row, four pixels per byte MSB-first, total 30,000 bytes. `byteIndex = y * 100 + (x >> 2)`; `bitShift = 6 - ((x & 3) << 1)`; OR index into initially zero-filled byte array.
- Example: indices [0,1,2,3] produce 0x1B. A uniformly black image is all 0x00, white all 0x55, yellow all 0xAA, red all 0xFF. These are upload test vectors, not panel transfer bytes. Do not assume yellow is rendered correctly on the owner's BWR panel.
- POST multipart `image` field, binary blob with filename `image.bin`; client checks HTTP success and displays response text.

Suggested unit tests: exact 30,000 byte length; pack/unpack all colors; row boundaries; four-color order test; orientation pattern; malformed length rejection; safe upload size limits. Trace receiver and actual display conversion before implementing hardware output. For a replacement BWR UI, map or omit yellow explicitly; preserve legacy decoding only if needed and documented.
