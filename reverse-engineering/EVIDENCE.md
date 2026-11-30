# Evidence ledger and binary verification

## Input artifacts (local/private)

Place the existing files under `evidence/private/` or use their original paths. They are deliberately not included in this documentation bundle. Do not commit them.

| File | Bytes | SHA-256 |
|---|---:|---|
| firmware.bin | 4194304 | `48423ba04b5c67a4a8fdf3440709b0c0d3fa6148e6f60a038ba0a487e30e9ba3` |
| hichi-app0.bin | 1320768 | `530c45467f9e198a73e872239b2fe209aacaf603aa597c9f20bb6595cdce6ddb` |
| hichi-control-panel.html | 8246 | `4a0304b500a9ac3bd05aae5678c5f2fb535f4df6d944fb5e591f8ebab26db59e` |
| hichi-image-upload.html | 7707 | `ec8f565a230471c3eb3e719df3429d1cb26361bb9a774f82bc798a6c207745ff` |
| IMG_1228.jpeg | 531807 | `e64f9b21c45a6e30c6b4d5d47a4ca9dd9ea78298467f8e678de55c5ad77e45e6` |
| schematic_rotated_inspect.png | 1624155 | `82cf0c3fe713dfd915a58bbd6f4ab047fe9c8ecc487185fa0e8d7111de584dcb` |

The full dump matches the previously reported esptool verification. This hand-off independently rechecked its partition table and application image against the supplied files; it did not connect to the device.

- Partition table starts at flash 0x8000, six 32-byte entries; MD5 record at 0x80C0. MD5 of entries = `b43513b122c41873a9010b82ec3a25bd`, matches stored value.
- App0 is exactly the supplied app file at flash 0x10000 through exclusive end 0x152740. ESP image magic 0xE9, seven segments, entry 0x403807E4; appended hash flag set.
- XOR image checksum = 0xF0 at app offset 0x14271F. Appended SHA-256 matches digest of bytes before 0x142720. End 0x142740.
- OTA data populated; app1 and coredump entirely erased (0xFF). App0 is the only populated application. Runtime boot selection was not separately observed.
- LittleFS signature at flash 0x3D0008 inside partition labelled `spiffs`; filesystem not fully mounted/decoded.
- Recovered HTML templates are exact contiguous byte matches in application image: control panel app offset 0x541, length 8246; image uploader app offset 0x1C135, length 7707.

## Search anchors for Ghidra

All offsets below refer to `hichi-app0.bin`, not full flash. In the first mapped segment, runtime address = 0x3C100000 + app-file offset. Add 0x10000 for full-flash offsets. Search for references, not just occurrences. UTF-8 strings and compressed instruction sequences may cause automatic reference analysis to miss some uses.

| String (or prefix) | App offset | Runtime address |
|---|---|---|
| HICHI AP ACTIVE | 0x2CC | 0x3C1002CC |
| EPD-Config | 0x2F4 | 0x3C1002F4 |
| SMART WEATHER | 0x36C | 0x3C10036C |
| INSIDE NTC100 | 0x390 | 0x3C100390 |
| OUTSIDE API | 0x3A0 | 0x3C1003A0 |
| OpenWeatherMap current weather URL prefix | 0x3E0 | 0x3C1003E0 |
| OpenWeatherMap forecast URL prefix | 0x480 | 0x3C100480 |
| /config.json | 0x4F0 | 0x3C1004F0 |
| sleep_time | 0x500 | 0x3C100500 |
| display_mode | 0x50C | 0x3C10050C |
| location | 0x51C | 0x3C10051C |
| temp_offset | 0x528 | 0x3C100528 |
| night_save | 0x534 | 0x3C100534 |
| Control panel HTML start | 0x541 | 0x3C100541 |
| /save | 0x271C | 0x3C10271C |
| /delete_images | 0x2724 | 0x3C102724 |
| /upload_ui | 0x2734 | 0x3C102734 |
| /upload_img | 0x2740 | 0x3C102740 |
| /update | 0x274C | 0x3C10274C |
| /generate_204 | 0x2754 | 0x3C102754 |
| /littlefs | 0x276C | 0x3C10276C |
| time.nist.gov | 0x2778 | 0x3C102778 |
| pool.ntp.org | 0x2788 | 0x3C102788 |
| LICH AM DUONG | 0x27C0 | 0x3C1027C0 |
| HICHI SYSTEM | 0x27E8 | 0x3C1027E8 |
| Arduino WebServer source path, version 3.3.2 | 0x2AF8 | 0x3C102AF8 |
| Image uploader HTML start | 0x1C135 | 0x3C11C135 |

Do not include adjacent raw strings indiscriminately: credentials are present. The supplied `tools/verify_firmware.py` validates the known artifact and prints metadata only; it does not dump secrets. Run `python tools/verify_firmware.py /path/to/firmware.bin` from the hand-off directory. Optional `--app` and `--html-dir` verify the extracted app and original HTML. No third-party dependencies, no hardware access.
