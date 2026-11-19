# Tab5 workspace

Firmware for the M5Stack Tab5 (ESP32-P4) and the tool that flashes it.

```
D:\Tab5\
├── .tools\                               shared ESP-IDF 5.5.2 toolchain, used by every firmware
├── Flash-Tool\                           web flasher (Chrome/Edge over USB)
│   └── Firmware\                         ready-to-flash packages, one folder each
├── NoSweatTime-Weather-News-Dashboard\   firmware project: source, scripts, tests, docs, releases
└── NoSweat-PC-Deck\                      firmware + Windows agent: PC volume, app launcher, clock, weather over USB
```

See `NoSweat-PC-Deck\README.md` for the PC Deck. Its `tools\build.ps1` works from this folder
even though the path has spaces.

## Flash a device

Double-click `Flash-Tool\start-flasher.cmd`, then follow the page. See `Flash-Tool\README.txt`.

## Work on a firmware

```powershell
cd D:\Tab5\NoSweatTime-Weather-News-Dashboard
.\tools\build.ps1
.\tools\test-ui.ps1
```

Then add the build to the flash tool:

```powershell
cd D:\Tab5\Flash-Tool
python make-catalog.py --add-build D:\Tab5\NoSweatTime-Weather-News-Dashboard\build --name "NoSweatTime-Weather-News Dashboard"
```

## Add another firmware

Create a new folder next to `NoSweatTime-Weather-News-Dashboard` (no spaces in the
name: ESP-IDF rejects project paths with spaces). Copy `tools\build.ps1`,
`tools\flash.ps1` and `tools\setup.ps1` from the existing project; they find the shared
toolchain in `D:\Tab5\.tools` automatically.
