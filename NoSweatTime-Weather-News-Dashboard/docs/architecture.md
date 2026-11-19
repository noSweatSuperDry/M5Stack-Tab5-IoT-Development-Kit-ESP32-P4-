# Architecture

`main.cpp` initializes NVS, configuration and the official BSP before creating
LVGL screens. Rendering uses a dedicated 16 KiB LVGL task, software landscape
rotation and partial draw buffers. UI events enqueue commands; they do not
perform networking, sensor transactions or file writes.

`app_model` holds bounded telemetry/configuration and a bounded 18-article feed.
A FreeRTOS mutex protects snapshots; no network, storage or sensor transaction
runs while holding that mutex. Service tasks own their peripheral handles.

| Module | Execution and responsibility |
|---|---|
| `dashboard_ui.cpp` | LVGL task: navigation, touchscreen editors, rendering and charts |
| `foundation.cpp` | Queue/worker: brightness NVS, device heap/uptime and press counter |
| `services/settings.cpp` | Versioned configuration validation, NVS commits and generation changes |
| `services/network.cpp` | C6-hosted station, scanned SSIDs, event-driven connectivity and bounded reconnect backoff; SNTP initialization |
| `services/content.cpp` | HTTPS, bounded response bodies, feed/weather refresh and SPIFFS cache |
| `content_parser.cpp` | Platform-independent RSS/Atom, HTML-to-text and weather parsing |
| `battery.cpp` | Manufacturer voltage estimate, current-based charging classification, debounce and low-battery hysteresis |
| `services/hardware.cpp` | BMI270, RX8130 UTC, INA226, external I2C, RS-485, SD CSV and backlight timeout |
| `services/audio.cpp` | Codec acquisition, level/waveform calculation, WAV recording and tone playback |
| `services/camera.cpp` | Sensor/video lifecycle, bounded frame wait, preview copy, QR decoding and snapshots |
| `services/diagnostics.cpp` | USB status/command console and non-echoed device-only credential provisioning |

Settings and commands use bounded queues. Brightness saves coalesce; other
commands reject submission if the command queue is full. Camera preview copies
are protected by a frame mutex; LVGL owns its independent display copy. SD
mount and file access share a storage mutex. Explicit validity flags prevent
unavailable sensors from appearing as zero measurements.

Hardware discovery data is separate from mock data: desktop tests implement
the model boundary in `tests/host/app_fixture.cpp`; production firmware never
links that fixture. Parser and UTC/calendar code is shared with the host tests.
The battery estimator is shared with the host tests. Weather motion uses native
LVGL shapes (sun, cloud, precipitation and lightning), requiring no GIF decoder
or network image download. Alerts and animations execute on the LVGL task.

Limitations: the firmware uses a factory app partition rather than OTA slots;
sleep is a backlight timeout rather than MCU deep sleep; the news parser does
not download full article pages or thumbnails. Long-term stability and render
performance need physical measurements. Camera sensor coverage follows the
selected upstream driver rather than invented device register sequences.
