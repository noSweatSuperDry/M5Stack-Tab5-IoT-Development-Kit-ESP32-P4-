# Third-party sources

- Official Espressif Tab5 BSP: Apache-2.0, vendored with original headers and
  license. Commit is recorded in README. Relative monorepo manifest paths were
  removed. A one-line LEDC clock-source patch lets camera XCLK and backlight
  coexist on ESP32-P4; see the inline comment in `src/bsp_display.c`.
- TinyXML2 11.0.0, commit `9148bdf719e997d1f474be6bcc7943881046dba1`, zlib license;
  original source and `LICENSE.txt` retained in `components/tinyxml2`.
- quirc QR decoder: upstream `dlbeer/quirc`, ISC license; original source and
  `LICENSE` retained in `components/quirc`.
- M5Unified battery estimate and signed current/charging convention: MIT,
  commit `96576a14247ddc935149145aa6b51943464120f1`. Source:
  [Power_Class.inl](https://github.com/m5stack/M5Unified/blob/96576a14247ddc935149145aa6b51943464120f1/src/utility/Power_Class.inl).
  License retained in `docs/licenses/M5Unified.txt`; `main/battery.cpp` records attribution.
- M5Stack UserDemo and official hardware documentation inform the INA226
  shunt value/register scaling, RX8130 registers, camera XCLK and expansion pin
  assignments. Links appear in hardware/connection notes.
- ESP-IDF and registry components (including LVGL, ESP-Hosted, codec and BMI270
  drivers) retain their upstream licensing and are pinned in dependencies.lock.

- Dashboard Clock font: 72px subset generated from the Montserrat Medium font bundled with LVGL 9.3.0. SIL Open Font License 1.1; see `licenses/Montserrat-OFL.txt`. Reproduce with `tools/generate_clock_font.py` and Pillow.
