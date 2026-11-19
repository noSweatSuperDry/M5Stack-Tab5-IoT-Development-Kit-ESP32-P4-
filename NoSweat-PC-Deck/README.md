# NoSweat PC Deck

Turns the M5Stack Tab5 into a desk control panel for your Windows PC:

- **Volume:** a slider, +/− buttons (hold to repeat) and mute. These control the Windows master volume, and changes you make on the PC show up on the Tab5.
- **App launcher:** big tiles for Discord, Chrome, Steam and the EA app, showing each app's own icon (taken from
  the installed program). Up to 6 apps, set in `config.json`.
- **Clock:** the PC's local time, with the date.
- **Weather:** current conditions and a 3-day forecast from [Open-Meteo](https://open-meteo.com) (no API key).

```
Tab5 (this firmware)  ── USB-C cable ──  PC (pc-agent\deck_agent.py, tray icon)
   touch UI                               Windows volume (Core Audio)
                                          starts apps
                                          local time + Open-Meteo weather
```

The Tab5 needs no Wi-Fi. Everything goes over the USB-C cable you also flash with (the ESP32-P4
USB-Serial/JTAG port, which shows up as a COM port). The cable also charges the Tab5's battery.

## 1. Build and flash the firmware

```powershell
.\tools\build.ps1
```

Quit the PC agent first if it is running (tray icon → Quit), because it keeps the COM port open. Then flash:

```powershell
.\tools\flash.ps1 -Port COM5
```

Or use the web flasher: `..\Flash-Tool\start-flasher.cmd` after adding the build:

```powershell
python ..\Flash-Tool\make-catalog.py --add-build .\build --name "NoSweat PC Deck"
```

The firmware uses the same partition table as the dashboard firmware, so you can switch between the two
by flashing either one.

## 2. Set up the PC agent (once)

Needs Python 3.10+ on the PC.

```powershell
.\pc-agent\setup-agent.ps1
```

Start it with `pc-agent\start-agent.cmd`. A tray icon appears; it is teal when the Tab5 is connected and amber
while waiting. To start it automatically when you sign in:

```powershell
.\pc-agent\install-startup.ps1
```

(`install-startup.ps1 -Remove` undoes it.) To see the log in a terminal while testing:
`.\pc-agent\.venv\Scripts\python.exe .\pc-agent\deck_agent.py --console`

## Settings (`pc-agent\config.json`)

Created on first run. Edit it from the tray menu (**Edit settings**), then choose **Reload settings**.

```json
{
  "port": "auto",
  "clock_24h": true,
  "weather": { "city": "Helsinki", "latitude": null, "longitude": null,
               "units": "metric", "refresh_minutes": 15 },
  "apps": [
    { "name": "Discord", "color": "#5865F2",
      "command": ["%LOCALAPPDATA%\\Discord\\Update.exe", "--processStart", "Discord.exe"],
      "icon": "%LOCALAPPDATA%\\Discord\\app-*\\Discord.exe" },
    { "name": "Chrome", "color": "#1A73E8",
      "command": ["%ProgramFiles%\\Google\\Chrome\\Application\\chrome.exe"] },
    { "name": "Steam", "color": "#2A475E", "command": ["%ProgramFiles(x86)%\\Steam\\steam.exe"] },
    { "name": "EA app", "color": "#F0465A",
      "command": ["%ProgramFiles%\\Electronic Arts\\EA Desktop\\EA Desktop\\EALauncher.exe"] }
  ]
}
```

- `port`: `"auto"` finds the Tab5 by its USB ID (303A:1001). Or set a fixed port such as `"COM5"`.
- `weather.city`: looked up with Open-Meteo geocoding. For an exact spot, set `latitude` and `longitude` instead.
  Use `"units": "imperial"` for °F and mph.
- `apps`: up to 6 entries. `command` is a program path plus optional arguments, a shortcut (`.lnk`),
  or a URL such as `"steam://open/main"`. `%VARIABLES%` are expanded. A tile shows "Not found on PC" if the path
  does not exist.
- `icon` (optional): where the tile's icon comes from. It can be an `.exe`/`.dll`/`.ico`, or an image (`.png`, `.jpg`).
  Wildcards are allowed, and the newest match is used. Without it, the icon is taken from the program in `command`.
  Discord needs it, because its `Update.exe` launcher has no icon. If no icon can be found, the tile shows the
  app's first letter.

## On the Tab5

- The dot under the clock shows the link: green means connected; amber means waiting for the PC agent.
- The eye button cycles the screen brightness (100 / 60 / 30 %).
- If the PC is off or asleep for over a minute and nobody touches the screen, the backlight dims to 8 %.
  It comes back when the PC reconnects or the screen is touched.
- Without the PC, the clock shows `--:--` until the agent sends the time once.

## Protocol

Newline-delimited JSON on the USB serial port. Every line starts with `@@`, so firmware log lines on the same port are ignored.

| Direction | Message |
|---|---|
| Tab5 → PC | `{"t":"hello","fw":"1.0.0"}`: sent at boot and every 3 s while not connected |
| Tab5 → PC | `{"t":"setvol","level":40}`, `{"t":"mute","on":true}`, `{"t":"launch","i":0}` |
| PC → Tab5 | `{"t":"time","local":<local epoch s>,"h24":true}` (every 30 s) |
| PC → Tab5 | `{"t":"vol","level":40,"mute":false}`: sent on change; polled every 250 ms |
| PC → Tab5 | `{"t":"apps","list":[{"name","color","ok"}]}`, `{"t":"launch","i","ok","msg"}` |
| PC → Tab5 | `{"t":"icon","i":0,"w":128,"h":128,"n":49152,"off":0,"d":"<base64>"}`: the app icon in LVGL RGB565A8, sent in 2400-byte chunks (`"n":0` clears it) |
| PC → Tab5 | `{"t":"wx",...}` (current + 3 days), `{"t":"ping"}` every 2 s; the Tab5 goes offline after 6 s of silence |

## Layout

| Path | Contents |
|---|---|
| `main/main.cpp` | Display and touch start-up (official BSP), charger enable, PC link and UI start |
| `main/pc_link.*` | USB-Serial/JTAG driver, protocol parsing, shared state behind a mutex |
| `main/deck_ui.*` | LVGL screen: clock, weather, app tiles, volume panel. All updates run on the LVGL task |
| `main/weather_icon.*` | Weather icons drawn from LVGL shapes (no image files) |
| `main/clock_font.c` | 96 px Montserrat digits (from the dashboard firmware; OFL, see `docs/licenses`) |
| `components/m5stack_tab5` | Vendored Espressif Tab5 BSP (copied from the dashboard firmware, with its local fixes) |
| `pc-agent/` | Windows companion: `deck_agent.py`, `win_volume.py` (Core Audio through comtypes), `app_icons.py` (icon extraction) |
| `tests/host/` | PC-side UI test: renders the screen with a fake PC link, taps tiles and buttons, and checks what would be sent to the PC |
| `docs/preview/` | Screenshots written by `tools\test-ui.ps1` |
| `tools/` | `build.ps1`, `flash.ps1`, `test-ui.ps1`; `idf-env.ps1` maps the workspace to a drive letter and runs CMake/Ninja directly, because ESP-IDF rejects paths with spaces |

The vendored BSP here has its camera driver removed (`src/bsp_camera.c` and the `esp_video` dependency).
This firmware doesn't use the camera, and that component's code generator fails on this workspace's path.

![Deck preview](docs/preview/connected.png)
