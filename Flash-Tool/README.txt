TAB5 FIRMWARE FLASHER (web)

Flash M5Stack Tab5 firmware from a web page over USB. Desktop Chrome or Edge.

FOLDER
  index.html, style.css, app.js   the web page
  Firmware\                       one subfolder per firmware build
  Firmware\firmware.json          list of builds, written by make-catalog.py
  make-catalog.py                 scans Firmware\ and writes firmware.json
  start-flasher.cmd               scans, starts a local server, opens the page

FLASH
1. Double-click start-flasher.cmd. The page opens at http://localhost:8090.
   Keep the black window open while flashing.
2. Connect the Tab5 with a USB data cable and close other serial monitors.
3. Click Connect and choose the Tab5's port (on this PC it was COM5).
4. Choose firmware:
   - Firmware folder: pick a build and an option.
       Full install       bootloader + partition table + app (recommended)
       App update only    just the app, fastest
       Single merged image  one file at 0x0; clears saved settings
   - My own files: drop .bin files, check the offsets.
5. Click Flash firmware. The Tab5 restarts when it finishes.
   Wi-Fi and settings are kept unless you tick "Erase the whole flash first".

ADD A NEW BUILD
  Option A: copy a folder into Firmware\ containing the .bin files
            (and flasher_args.json from the ESP-IDF build if you have it),
            then restart start-flasher.cmd.
  Option B: from this folder run
            python make-catalog.py --add-build D:\Tab5\NoSweatTime-Weather-News-Dashboard\build --name "My build"
  Optional info.json in a build folder:
    {"name": "...", "version": "1.0.0", "date": "2026-11-19",
     "chip": "ESP32-P4", "notes": "..."}

NOTES
- Opening index.html directly from disk can't read the Firmware folder;
  use start-flasher.cmd (My own files may still work from disk).
- The page loads esptool-js 0.7.1 from unpkg.com, so it needs internet access.
- Files from the Firmware folder are checked against their SHA-256 before writing.
- If Connect fails: close other serial tools, pick 115200, or hold the Tab5's
  BOOT button while plugging it in.
- To host online: upload this folder to any HTTPS static host and run
  make-catalog.py first so firmware.json is up to date.
