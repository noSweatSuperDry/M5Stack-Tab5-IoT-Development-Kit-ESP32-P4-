# Test report â€” 1.0.0 validation build

14 November 2026, Europe/Helsinki. Source, package and physical-device evidence
are distinguished below. The earlier Phase 1 report is retained separately.

## Build and desktop tests

ESP-IDF 5.5.2 / ESP32-P4, LVGL 9.3.0, LVGL port 2.8.0, ESP-Hosted 1.4.0 and
Wi-Fi Remote 0.8.5 compile successfully. Resolved versions/hashes are in
`dependencies.lock`. The application fits the 6 MiB factory partition.

The actual UI and shared parsers run in a headless Windows LVGL test build.
Hardware/service values are explicit fixtures, never linked into firmware.
The tests pass for:

- RSS 2.0 and Atom, malformed/oversized XML, duplicate titles/URLs, HTML summary
  cleanup, UTF-8 truncation, weather JSON and null/missing values.
- Configuration bounds, HTTPS feed requirement, UTC epoch and leap-day conversion.
- Manufacturer battery estimate, unknown/invalid readings, 0â€“100 clamping,
  charging/discharging debounce, low level and recovery hysteresis.
- Full-screen keyboard within the display, Wi-Fi scan-list selection and saved
  edited values, every settings group, reader, eight tool pages and command wiring.
- Expand/collapse bottom hardware menu and Diagnostics access through Settings.
- Top-center percentage, large AM/PM clock, changing weather-animation frames,
  charging alert, low-battery alert and dismissal, all nine touch-test targets.
- Screen bounds and 56-pixel button targets. Representative pages were rendered
  and inspected, including the enlarged clock and keyboard correction.
- After warm-up, 100 further full navigation cycles show no net LVGL allocation
  loss (33,483,600 bytes free both before and after in the recorded run).
  Stress navigation drains deferred LVGL deletion/animation work before taking
  both measurements. It suppresses repeated rasterization during the lifecycle
  loop; it is not a render-performance or 24-hour firmware test.

## Connected Tab5 evidence

COM5: ESP32-P4 revision 1.3, 16 MiB flash, 32 MiB PSRAM at 200 MHz, ST7123
display/touch firmware 3. The user confirmed correct display and 9/9 physical
touch targets in the foundation build. Subsequent updates preserve NVS.
The requested full erase was performed only for the initial foundation flash;
later flashes replace generated image ranges and verify all write hashes.

Verified before final layout update:

- Existing C6 firmware brings up SDIO using CLK12/CMD13/D0â€“D3 11/10/9/8 and reset15.
- Wi-Fi station connects with saved device-only credentials. NTP synchronizes
  and saves UTC to the RX8130 RTC. Certificate-validated HTTPS returns 18 real
  news items and valid weather. Default feed URLs were also checked from the PC.
- BMI270 initializes and delivers changing real acceleration/gyro samples.
- INA226 reads a pack voltage around 7.746 V and live current values. New code
  normalizes Tab5 shunt polarity to positive charging, matching M5Unified.
- ES7210 opens successfully and delivers nonzero relative microphone samples.
  A five-second recording reports saved WAV on the card.
- microSD mounts in SPI mode; CSV logging reaches 19 rows. Logging and microphone
  sampling were then stopped after the checks.
- Source/host validation of battery alerts uses simulated current/low states;
  no artificial low readings are injected into the physical firmware.

The earlier scaled-clock build triggered the LVGL task watchdog during device checks (`final-camera-check.log`). The clock now uses a native 72px font and unchanged labels are not invalidated. Final device results are recorded separately below. The LEDC
camera/backlight shared-clock failure found during testing was fixed by using
PLL_DIV for both peripherals on separate timer/channels. QR code/data buffers
were moved to PSRAM to avoid exhausting the camera task stack.

## Final layout and device checks

The updated build flashes successfully with verified hashes. `menu-update-boot.log`
records boot, saved Wi-Fi connection, NTP synchronization and validated HTTPS,
without the previous LVGL watchdog error. The native 72px clock removes the
runtime transformation; repeated labels only invalidate when their text changes.

`menu-update-camera-start.log`, `menu-update-camera-capture.log`,
`menu-update-media.log` and `menu-update-media-finish.log` verify:

- 18 live news entries and valid weather after boot; BMI270 sampling continues.
- Battery estimate 71%, pack voltage approximately 7.743 V, idle current about
  -1 mA. The board was not reporting charging; charging alerts remain tested
  with host fixtures, not falsely inferred from USB connection.
- SC202CS detected, camera opens at 1280x720 and reaches 460 frames.
- A PPM snapshot is saved to microSD, and camera stop succeeds.
- A new five-second microphone WAV is saved; microphone stop follows.
- Bottom menu expand/collapse, Settings Diagnostics, all eight tools and 100
  navigation cycles pass in the actual LVGL host build. Final screenshots are
  under `docs/preview/`; device-specific final touch/layout review remains manual.

News now uses a fixed 30-minute schedule measured from fetch start, requests
cache revalidation, refreshes on reconnect and retries partial/complete failures
at 30 seconds. The source path is checked; a full 30-minute timing capture is
not claimed. Stale cached content stays explicitly marked while offline.

A 60-second post-media smoke soak (`menu-update-soak.csv` / `.json`) captures
six health samples at uptime 88–139 seconds with no reboot, panic or watchdog
markers. Internal free memory is 59,191–59,443 bytes and PSRAM stays at
27,253,116 bytes. This short run passes; it does not substitute for 24 hours.

## Remaining physical validation

The 24-hour stability run, battery discharge calibration against a fuel gauge,
physical low-battery threshold, color accuracy, frame rate and touch latency
are not claimed. `tools/soak.py --port COM5 --seconds 86400` collects a separate
endurance record. Review memory trends as well as reboot/panic evidence.

External SHT3x/BH1750 readings and RS-485 exchange need compatible connected
hardware. Their drivers, command paths and unavailable/error handling are
implemented, but an empty scan/RX does not verify a sensor or peer connection.
Camera QR decoding requires a readable QR target and a supported camera sensor.

The BSP can emit nonfatal SD initialization/LFN warnings even with successful
mounts; file-write success and telemetry are the acceptance evidence. The codec
can emit a channel-disable warning during reconfiguration; microphone opening
and recording subsequently succeed. No calibrated dB SPL is claimed.

## Artifacts and reproduction

`tools/build.ps1 -Package` builds, packages and verifies image hashes, flash
range non-overlap, merged-image content and application partition fit.
`tools/test-ui.ps1` reproduces parser/UI tests. `tools/device_console.py` sends
bounded status/tool commands and redacts Wi-Fi provisioning output.
The final package is under `release/1.0.0/`, including binaries, ELF, config,
dependency lock, source ZIP, this report and SHA256SUMS.

## Approved scrolling layout and Wi-Fi indicator

The final UI revision enlarges the native clock to 96px, removes the requested
headings/helper/status line and TAB5 subtitle suffix, and adds the Wi-Fi state
button. The real LVGL host test verifies connected/offline state transitions,
Wi-Fi-button navigation, automatic downward news movement, pause during touch,
and looping back to the top. The 100-cycle allocation check is unchanged at
33,483,600 free bytes before and after. Physical checks are recorded in the
final-ui logs and soak results after this revision is flashed.

The first scrolling-device run (`final-ui-boot.log`) exposed an idle-task watchdog
warning during continuous software rendering. Yielding only between buffer flushes
was insufficient (`final-ui-verified-boot.log`). A temporary event trace showed
frames completing, with sustained rendering load. The final configuration pins
LVGL to core 1 and yields 20ms after each refresh in the task-context REFR_READY
event. Watchdog checks stay enabled; trace logging is removed. Final acceptance
uses `final-ui-scheduled-boot.log` and `final-ui-soak.csv` / `.json`.


## 2026-11-14: Connectivity, display activity and extra news sources

Wi-Fi retries initialization/API failures, handles stopped-radio/lost-IP events,
checks the link every 10 seconds and restarts the station after 60 seconds offline.
Unrelated settings saves retain the connection; radio power saving is disabled.

Display settings offer Always on, Touch timeout and Sound + touch / 10 minutes.
Sound monitoring runs locally without recording (unless Record is requested).
Relative RMS >= 1% or peak >= 10% renews the ten-minute timer. Background noise
can keep it awake; quiet clicks may be missed. Stop microphone stops the manual
monitor; background listening continues while sound display mode is selected.
Existing credentials/custom feeds/timeouts migrate from v1 settings.

Yle English, Bangladesh Daily Star and Google News are individually selectable
alongside the six category feeds. Three headlines per source fit the 27-item list.
Google item source metadata supplies publisher names. All three live feeds
returned HTTP 200 and valid RSS in desktop checks. Daily Star's final HTTPS URL
is https://www.thedailystar.net/taxonomy/term/107/rss.xml (avoids its redirect).

Host regressions cover v1/v2 migration, preserving Wi-Fi SSID and always-on/custom
timeouts, sound/touch wake and exact inactivity boundaries, Google publishers,
display mode saves, source switches, plus existing parser/navigation tests.
Firmware compilation and release integrity checks are performed for this update.

Not flashed or physically validated. Router outage recovery, microphone speech
and click sensitivity, ten-minute backlight sleep/wake and sustained connectivity
require a connected device test.
