# Test report — 0.1.0 foundation

Date: 14 November 2026 (Europe/Helsinki).
Release scope: Phase 1 firmware for first physical display/touch acceptance.
Firmware is flashed and boots on the connected Tab5. Phase 1 display/touch
acceptance passed using serial evidence and the user's on-device confirmation.
The complete dashboard MVP is not delivered.

## Software evidence

- ESP-IDF v5.5.2, target ESP32-P4: build succeeds with LVGL 9.3.0 and
  esp_lvgl_port 2.8.0. Full dependency resolution is in `dependencies.lock`.
- Native application image is 906,976 bytes and fits the 0x600000-byte factory partition.
- Packaged hash verification, ESP32-P4 flash map, non-overlapping flash ranges,
  merged-image byte comparison and partition-fit checks pass. `esptool image_info`
  reports a valid application checksum and validation hash.
- The actual `main/dashboard_ui.cpp` compiles and runs against LVGL 9.3.0
  on Windows using a headless 1280×720 RGB565 display.
- Pointer input drives all nine touch targets and reaches the completion state.
- Dashboard, settings, diagnostics and all eight unavailable-tool pages navigate
  successfully. A dashboard button returns home from each page.
- Settings completion feedback passes with the explicit desktop settings fixture.
- Screen bounds and minimum 56×56 button targets pass.
- 100 cycles through diagnostics/settings/touch and back to home (600 transitions)
  complete without a crash or net LVGL allocation loss. Free bytes before:
  33,521,512; after: 33,521,544. The desktop allocator is a 32 MiB LVGL pool;
  firmware uses the configured C library allocator. This is a UI lifetime check,
  not an embedded memory/endurance result.
- Rendered dashboard, touch, settings and diagnostics PNGs were visually inspected.
  Settings endpoint label alignment was corrected and checks rerun.

The desktop state in `tests/host/host_main.cpp` is **test fixture data**: RAM,
uptime, NVS and backlight results are not physical measurements. It substitutes
only the hardware/service boundary; UI code and LVGL rendering are shared.
The firmware itself uses real device heap, uptime, touch count and NVS results.

## Build issues resolved

Windows component extraction exceeded the default cache path length. The build
script now sets `IDF_COMPONENT_CACHE_PATH` inside the short workspace path.
The initially resolved port 2.9.0 used a display callback absent in IDF 5.5.2;
the application pins compatible port 2.8.0. No managed dependency source was
patched to conceal either failure.

## Connected-device evidence

On COM5, esptool identified ESP32-P4 revision v1.3 and 16 MB flash. At the
user's request the backup was stopped, the full P4 flash was erased, and the
bootloader, app and partition table were flashed. All write hashes verified.
No complete backup was produced. The C6 coprocessor was not changed.

The captured `docs/hardware-boot.log` confirms 32 MB PSRAM at 200 MHz and a
passing startup memory test; ST7123 display/touch firmware 3; successful
display/touch initialization; and the 1280×720 landscape UI reaching ready.
An upstream ST7123 initialization warning reports its 36h command is overwritten
by the supplied initialization sequence; initialization continued successfully.
No panic or reset loop was observed during the bounded capture.

An earlier live serial capture recorded brightness changes to 29% and 42%,
with display and NVS results both ESP_OK. Following a USB reset the full boot
log shows the saved brightness restored to 42%. Persistence across that reset
is verified; power-removal persistence has not been tested separately.

The user subsequently confirmed: "Display correct; 9/9 targets work" in response
to the requested display, nine-target and return-to-dashboard check. This is
user-reported physical acceptance, distinct from the serial-log evidence.

Still unverified: instrumented color/touch-latency/PWM measurements,
power-removal persistence, extended real-heap behavior, and 24-hour stability.

## Not implemented in this release

Wi-Fi/C6 integration, RTC/NTP wall clock, online news/weather and caching,
news reader, BMI270 sampling/graphs, battery/power measurement, audio, camera,
QR decoding, SD logging, RS-485, external sensors, sleep and extended settings.
The UI states these limitations explicitly. No fake feed or sensor readings,
calibrated dB values or unvalidated battery percentages are displayed.

## Reproduce

```powershell
.\tools\build.ps1 -Package
python -m pip install --target .tools/host ziglang==0.17.1 pillow==13.0.0
.\tools\test-ui.ps1
python tools/verify_release.py
```

The package contains `SHA256SUMS`, a merged image for offset 0x0, separate
flash images, generated flash map, ELF, resolved dependencies and configuration.
`tools/verify_release.py` validates hash integrity, merged bytes, flash-range
non-overlap and application fit against the generated partition table.
