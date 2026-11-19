# NoSweatSuperDry Dashboard — M5Stack Tab5

Native ESP-IDF 5.5.2 / LVGL 9.3 firmware for the 1280×720 landscape touchscreen.
Version 1.0.0 implements the dashboard and hardware tools from the project
specification. Connected-device checks and remaining validation are recorded in
[the test report](docs/test-report.md); this is a validation build, with no
claim of a completed 24-hour endurance test.

## Use

- **Wi-Fi:** Settings → Wi-Fi → Scan Wi-Fi → choose a network → password →
  OK/connect. A manual SSID field supports hidden networks. Credentials persist
  in device NVS and are not compiled into source or printed in diagnostic logs.
- **Dashboard:** large 12-hour AM/PM clock without seconds, date, animated weather and two-day forecast;
  six news categories and paged publisher headlines with relative age ("12 min ago"). Tap a
  headline to read its feed-provided summary. All eight tools sit in a permanent dock along
  the bottom; every page has a back arrow at top left.
- **Time:** NTP after Wi-Fi connection; the RX8130 RTC stores UTC for offline
  boots. Default timezone is Europe/Helsinki with DST. Settings accept a POSIX
  timezone rule. Clock format follows the requested AM/PM layout without seconds.
- **Weather:** Open-Meteo current temperature, humidity, wind and WMO conditions,
  plus today's/tomorrow's high and low. Set location name and coordinates;
  Celsius/km/h and Fahrenheit/mph are supported. No API key required.
- **News:** latest RSS 2.0 or Atom headlines; these are explicitly **not**
  popularity-ranked trending stories. Six sources, each with its own tab after **All**: Custom RSS
  (your own URL, empty until set), Helsinki Times, Yle News (English), Prothom Alo English, Google News
  (top stories) and The Daily Star (front page). Up to 5 newest headlines per source. In
  Settings → News feeds, pick a source to switch it on or off or replace its HTTPS URL.
  Titles/URLs are deduplicated. Publisher summaries may be short or unavailable.
- **Offline:** retain cached news/weather in the dedicated SPIFFS partition,
  with loading, error and stale indicators. HTTPS uses certificate validation.
  Automatic redirects are disabled; configure the final HTTPS feed URL.

## Hardware tools

| Tool | Implementation |
|---|---|
| Motion analyzer | BMI270 acceleration in g, gyro in deg/s, magnitude/movement and rolling acceleration traces |
| Sound monitor | ES7210 microphone waveform and relative RMS/peak; five-second mono PCM WAV recording to SD; speaker tone |
| Camera / QR | V4L2 RGB565 preview, 320×240 PPM snapshots to SD, quirc decoding; start/stop and bounded frame timeout |
| Battery & power | Top-center battery icon with estimated percentage; INA226 voltage/current/power; debounced charging and low-battery alerts |
| Wi-Fi diagnostics | Connection/IP/RSSI, disconnect count, nearby networks, reconnect and service refresh |
| microSD logger | SPI mount, start/stop CSV logging, UTC and validity flags, configured sample interval |
| RS-485 | Receive monitor in hex and explicit text transmit; configurable baud, 8N1, hardware half-duplex direction |
| External sensors | Grove I2C scan, SHT30/31 temperature/humidity with CRC, BH1750 light with validity checks |

Battery percentage uses M5Stack M5Unified's Tab5 2S voltage estimate, not a
coulomb-counting fuel gauge. The header and power screen label it estimated.
Charging follows M5Stack's signed INA226 current threshold, stable for three
samples; the charger BAT_STAT pin is not treated as a charging flag. A visual
alert appears on charging and at 20% or less, recovering at 25%. Invalid readings
show `--%` and do not trigger low-battery alerts. The normal board charger enable
and active-low QC control are configured at startup using M5Stack's sequence.
Initialization errors are shown on the power screen and USB `status` output.
No calibrated dB SPL is claimed. Absent peripherals show
unavailable/error states. Camera operation depends on the fitted sensor being supported by the
selected Espressif sensor driver; see [hardware notes](docs/hardware.md).

Settings use a side menu (Wi-Fi, Display, Time, Weather, News feeds, Sampling, RS-485,
Diagnostics) and save each change immediately; only Wi-Fi waits for **Connect**. They cover
brightness, color theme, display timeout, time-zone presets, feed selection, weather refresh,
motion sampling, CSV interval and RS-485 baud. Display timeout turns the backlight off
while retaining touch wake and background services; it is not deep sleep.

**Color themes:** Midnight (default), Graphite, OLED black, Ocean and Daylight set the
background, card, text and accent colors. The UI rebuilds in place when you pick one.

**Motion wake:** with the switch on (default), picking up or nudging the Tab5 lights the
screen for 30 s, 1, 5 or 10 minutes (default 1 minute). The BMI270 gyro triggers when its
rotation rate reaches 60, 30 or 12 deg/s for Low, Medium or High sensitivity (default
Medium). Motion wake works alongside touch and sound wake and never turns a lit screen off
early.

Settings → Display offers **Always on**, **Touch** (with 1/5/10/30/60-minute presets), and
**Sound + touch** (10 minutes). In sound mode, nearby speech or audible clicks
can wake the display and restart the ten-minute timer. This uses relative
microphone levels (RMS ≥ 1% or peak ≥ 10% of full scale), not speech recognition;
background noise can keep it awake and quiet clicks may be missed. Listening
runs locally without saving audio unless Record is explicitly requested.
Stopping the Sound monitor does not disable listening while sound mode is selected.
Selecting another display mode stops background listening; manual monitoring can
still be started. Existing saved credentials, custom feeds and timeout settings
are migrated (settings v1 and v2 upgrade to v3 with the Midnight theme and motion wake on);
select the sound mode explicitly on an upgraded device.

Wi-Fi uses bounded retries, a link check every ten seconds and a station restart
after a minute offline. Radio power saving is disabled; the backlight timeout
never disables Wi-Fi. Unrelated settings changes no longer disconnect the radio.

## Build and flash

Windows prerequisites: Git, Python 3.12 and PowerShell. First setup downloads
tooling under the shared `D:\Tab5\.tools` folder (one level above this project);
nothing needs a global ESP-IDF installation.

```powershell
cd D:\Tab5\NoSweatTime-Weather-News-Dashboard
.\tools\setup.ps1
.\tools\build.ps1 -Package
.\tools\flash.ps1 -Port COM5
```

The generated package is `release/1.0.0/`. The merged image is for offset
**0x0**; the flash script uses generated separate-image offsets. Flashing
replaces the P4 firmware and partition table. The scripts do not update the C6
or perform a full-chip erase. Routine upgrades retain NVS and cached data.

Pinned dependencies are in `main/idf_component.yml` and `dependencies.lock`.
The official BSP is vendored at commit
`fb5714e02cf4289d6f092f817a7ef1e0b72a49ed`, with only monorepo manifest paths
removed. Display detection supports ILI9881C/GT911, ST7123 and ST7121.
Hosted Wi-Fi uses the official M5Stack SDIO pins and the existing C6 firmware.
SD runs over SPI to avoid a shared SDMMC-host conflict. One documented BSP
compatibility patch selects a common PLL_DIV LEDC clock for backlight and camera XCLK.

## Tests and diagnostics

```powershell
python -m pip install --target ..\.tools\host ziglang==0.17.1 pillow==13.0.0
.\tools\test-ui.ps1
python tools/verify_release.py
..\.tools\espressif\python_env\idf5.5_py3.12_env\Scripts\python.exe tools/device_console.py --port COM5 --command status
```

The host tests compile the actual UI and content/configuration parsers. Screens
in `docs/preview` use **labelled desktop fixtures**, not physical readings.
The UI test exercises the reader, full-screen keyboard, Wi-Fi picker, settings,
tool command wiring, touch grid and allocation lifetimes. Stress navigation
suppresses repetitive rasterization after all pages have been rendered once;
this is not a frame-rate benchmark.

USB commands: `status`, `scan`, `reconnect`, `refresh`, `sd`, `log`, `sensors`,
`audio-start`, `audio-stop`, `record`, `tone`, `camera-start`, `camera-stop`,
`capture`, `send TEXT`. Wi-Fi provisioning also accepts JSON through
`tools/device_console.py --wifi` on stdin, without placing passwords in a
command-line argument or source file.

For an endurance run:

```powershell
..\.tools\espressif\python_env\idf5.5_py3.12_env\Scripts\python.exe tools/soak.py --port COM5 --seconds 86400
```

Review the CSV memory trend as well as reset/panic results. See
[architecture](docs/architecture.md), [API setup](docs/api-setup.md) and
[external connections](docs/connections.md).

### Navigation and refresh behavior

Hardware tools open from the dock along the bottom of the dashboard; Sound, Camera and Logger icons light up while they run in the background. Each tool page shows key readings as large tiles. Battery and power keeps a 30-minute voltage/current trend (one point every 10 s) even while you are on other pages. System Diagnostics (firmware version, memory, uptime, touch count) is in Settings.

News automatically requests the latest publisher feeds every 30 minutes, immediately on startup/reconnection, and on manual refresh. Failed or partially failed news refreshes retry at the next 30-minute interval; offline cached headlines are marked stale. Publisher update frequency and connectivity determine which new articles are available. The news interval is fixed, including when loading older saved settings.

The clock uses a native 96-pixel Montserrat subset (SIL OFL) rather than a runtime-scaled label. Unchanged label content is not redrawn.

News shows four headlines per page with page dots and advances every ten seconds. The selected category is highlighted. Previous and next icons navigate pages; the refresh icon requests fresh news. Touch pauses automatic paging. The status bar shows Wi-Fi (Online in the accent color, Offline muted; tap for diagnostics), battery level with a charging icon (tap for power), and a settings gear. Other pages also show the time there. The old footer debug line moved to Diagnostics.

Rendering: news rows are created once and relabelled when paging, widgets share theme styles instead of per-object copies, text and status refresh once a second while only live tools (motion, sound, camera) update every 200 ms, and charts draw lines without point markers.
