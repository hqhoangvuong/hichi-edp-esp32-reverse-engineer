# Skip Identical Refreshes Implementation Plan

**Goal**  
Avoid the measured 21-second panel refresh when the complete visible frame matches the most recent successful update.

**Approach**  
Render once before enabling the panel. Hash the packed framebuffer and compare it to a versioned SHA-256 digest in the prototype's NVS namespace. For a changed or missing digest, clear the saved record before touching the panel. Record the new digest after refresh, power-off, and hibernate complete successfully. An interrupted update therefore requires a full refresh on the next boot.

- [x] Verify that the original entry point lacked a cache check before GPIO and SPI setup.
- [x] Implement the persistent frame comparison in `prototype/main/display_test.c` and declare its ESP-IDF dependencies. Preserve the prepared frame during the initial white RAM write and preserve the full refresh sequence.
- [x] Verify source-level ordering and rebuild the ESP32-C3 image. Document the expected first-boot and subsequent-boot behavior.
- [x] On an authorized hardware run, observe a full refresh with no cached frame, then verify that a later boot with the same frame logs a skip. The digest also survived an app-only reflash.
- [x] Exercise a different frame against an existing digest. The black-square variant refreshed in 21,018 ms and saved its digest. The next boot with that variant skipped the refresh.

Future renderers should compose all visible changes into the framebuffer before invoking the update. Partial refresh timing and image quality require a separate hardware benchmark.
