# Display Driver Implementation Plan

- [x] Extract the stock-compatible SPI and power sequence into a reusable ESP-IDF component that accepts a complete packed frame.
- [x] Preserve the last-good frame digest and invalidate it before any changed display update. Reject malformed frames before accessing GPIO or the display cache.
- [x] Add an explicit diagnostic build for alternating small black/white and color updates against a full-frame baseline. Log BUSY duration and leave the diagnostic path disabled in the normal build.
- [x] Verify both ESP-IDF 6.1 builds, the register sequence, and rectangle geometry. A host harness compiled the driver's cache logic with mocked NVS and injected a failed refresh after cache invalidation. Retrying the old frame forced a full update.
- [x] Record the Hichi's region benchmark. Six timings of 20,998–21,002 ms missed the 10-second target against the 21,012 ms full-frame baseline. Keep full refresh for normal operation. Visual artifact observations did not determine the timing decision.
