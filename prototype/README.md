# ESP32-C3 display prototype

This ESP-IDF 6.1 project exercises the reusable [Hichi display component](components/hichi_display/include/hichi_display.h). Call `hichi_display_show(frame, size, &refreshed)` from a single task with SPI2 available. It accepts exactly 30,000 bytes in row-major order, with four 2-bit indices per byte, leftmost pixel first. The indices are black, white, yellow, and red. The demo builds the [four-color pattern](../reverse-engineering/display-test-pattern.png) with a black square in the upper-right quadrant.

If the packed frame matches the SHA-256 digest saved after the last successful update, the demo logs `Frame unchanged. Skipped panel refresh.` and leaves the panel untouched. Otherwise the component initializes the panel, fills display RAM white, writes the prepared frame, refreshes once, powers off the panel and sends its hibernate command. The ESP32 remains awake so the serial log is available.

The digest lives in the prototype's `hichi_epd` NVS namespace. A changed frame invalidates the previous record before the panel is enabled. The digest is saved only after a successful refresh and shutdown. The prototype stops and logs NVS errors without erasing the partition.

The pinout and command sequence come from the [stock firmware analysis](../reverse-engineering/display-driver-findings.md). The prototype drives GPIO3 as the stock firmware does. Its board-level function is still unverified. ESP-IDF uses a DMA transfer for each 30,000-byte payload and scheduler-rounded delays for the reset and BUSY polling. The 50-second BUSY timeout aborts the test without issuing later panel commands.

## Build on Windows

From the repository root, in PowerShell with the installed Espressif tools:

```powershell
. 'C:/Espressif/tools/Microsoft.v6.1.PowerShell_profile.ps1'
Set-Location prototype
idf.py --version
idf.py --no-ccache -D HICHI_REGION_BENCHMARK=OFF build
```

The target is ESP32-C3 with 4 MiB flash. The application image is `build/hichi_display_prototype.bin` inside the prototype directory. The local toolchain uses ESP-IDF v6.1, RISC-V GCC 15.2.0, and esptool 5.3.1.

## Spare-hardware acceptance

Review panel compatibility and obtain owner approval before flashing equivalent spare hardware. On the spare, a passing test shows the [same layout as the stock result](../reverse-engineering/display-test-pattern-result.jpg). Check the serial log for BUSY release after reset, power-on, refresh and power-off, then the hibernate completion message. The message confirms that the hibernate command was sent. An independent measurement is needed to confirm panel sleep current.

## Original Hichi test

With owner approval, esptool 5.3.1 wrote and verified the bootloader, partition table, and app on COM4 using the ROM loader. A USB serial reset entered ROM download mode. After an ESP32-C3 watchdog reset, the prototype reported BUSY release after 21,016 ms for refresh and 160 ms for power-off, followed by the hibernate completion message. The owner confirmed that the display showed the expected four-color pattern and orientation. Panel sleep current remains unmeasured.

The frame-cache test updated only the application on COM4. The first boot logged a 21,016 ms refresh and saved the digest. A follow-up boot after an app-only reflash logged `Frame unchanged. Skipped panel refresh.`, confirming that the digest persisted and the unchanged path skipped the panel. The prototype delays that serial message by three seconds to allow native USB to reconnect. The skip decision occurs before the delay.

The changed-frame test added a 40 × 40 black square to the white quadrant and again updated only the app. With the original digest present, the first boot measured 21,018 ms for refresh and 160 ms for power-off, sent hibernate, and saved the new digest. The next boot logged the skip message. The owner confirmed the black square was visible in the upper-right white quadrant.

## Region benchmark

From the same activated PowerShell in `prototype`, build the diagnostic app separately:

```powershell
idf.py --no-ccache -B build-region -D SDKCONFIG=sdkconfig.region -D HICHI_REGION_BENCHMARK=ON build
```

The diagnostic draws a full baseline, then updates a 40 × 40 square starting at x=240, y=32. It alternates black and white twice, then changes the square to red and yellow. A 30-second pause before each update gives time to inspect or photograph the screen. Record BUSY duration, ghosting, color accuracy, and any change outside the marked area. The original black square at x=320 remains a reference. The benchmark invalidates the frame cache so the next normal app boot redraws a full frame.

On the original Hichi, the full-screen baseline took **21,012 ms**. The six region updates took **20,998–21,002 ms** of BUSY time across all black/white, red, and yellow transitions. Power-off took 160 ms and the benchmark sent hibernate. The normal app uses full refresh because the region path missed the 10-second target. Visual artifact observations remain separate from the serial timings.

A host test of the actual cache control flow injected a refresh failure after cache invalidation. A subsequent call with the old image performed a full update. This test used mocked NVS and panel operations.

## Normal driver acceptance on COM4

The app-only flash of the normal build verified successfully. On the first boot after the diagnostic, the normal driver measured 21,016 ms for full refresh and 160 ms for power-off, sent hibernate, and saved the new digest. On the next boot it logged `Frame unchanged. Skipped panel refresh.`. The normal display app is installed on the Hichi.
