NOSWEATS DASHBOARD - M5Stack Tab5 firmware 1.0.0

Saved from the latest completed build in D:\Tab5\build (14 November 2026).

INSTALL FROM YOUR COMPUTER
1. Run start-installer.cmd. Python 3 is required; the launcher uses the
   project's bundled Python if this folder is still inside D:\Tab5.
2. Open http://localhost:8080 in desktop Chrome or Edge.
3. Connect the Tab5 with a USB data cable and close other serial monitors.
4. Click Install firmware and select the Tab5 serial port.
5. Leave Erase device unchecked to retain Wi-Fi/settings and cached data.
6. Keep USB connected until finished. Restart the Tab5 if necessary.

Opening index.html directly cannot fetch the firmware files. Use the launcher.
Internet access is needed for the ESP Web Tools library.
Configure Wi-Fi from Settings > Wi-Fi on the device after installation.
This package targets the Tab5 ESP32-P4, not the C6 radio.

HOST ONLINE
Upload this entire folder to an HTTPS static web host. Keep the firmware/
subfolder and manifest.json alongside index.html at the same relative paths.
No server application or build step is needed.

FILES
manifest.json: web installer manifest with the exact build flash offsets.
firmware/bootloader/bootloader.bin: bootloader at 0x2000, patched by esptool
  for DIO / 80 MHz / 16 MB, then extracted from the merged image.
firmware/partition_table/partition-table.bin: partition table at 0x8000.
firmware/nosweat_dashboard.bin: application at 0x10000.
firmware/nosweat_dashboard-1.0.0-merged.bin: manual flash image at 0x0.
  This image includes padding over saved-data areas; it can clear settings.
flasher_args.json: original ESP-IDF flash map for reference.
build-info.json: build provenance, sizes and SHA-256 hashes.
SHA256SUMS: checksums for all package files other than itself.

The web installer writes separate images to preserve NVS/cached data when
Erase device is unchecked. Selecting erase deletes those saved data.
The firmware is a validation build; no completed 24-hour endurance test is claimed.
The package has been checked for binary integrity and partition fit. Actual
USB browser flashing still requires a connected Tab5 and user port selection.

ESP Web Tools documentation: https://esphome.github.io/esp-web-tools/
Tab5 documentation: https://docs.m5stack.com/en/core/Tab5
