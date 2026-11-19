# Hardware and compatibility

Target: M5Stack Tab5, ESP32-P4, native 720×1280 panel rotated to landscape.
Expected module: 16 MB flash / 32 MB PSRAM. Device identity, flash capacity,
silicon revision and fitted display must be confirmed after connection.
Configuration uses the official example's pre-v3 ESP32-P4 revision selection;
later silicon must be reviewed before flashing.

Connected-device discovery on 14 November 2026: COM5, USB VID/PID 303A:1001,
ESP32-P4 revision v1.3, 40 MHz crystal, 16 MB flash (manufacturer 0x46,
device 0x4018), USB-Serial/JTAG. These values were read with esptool 4.13.0.
This confirms the silicon/flash selection; panel and touch acceptance is separate.
The subsequent boot log detects ST7123 display and touch, firmware 3, and
32 MB PSRAM at 200 MHz. The UI reaches ready in landscape. The user confirmed
correct display output and all nine physical touch targets working.

References consulted:

- [M5Stack Tab5 documentation](https://docs.m5stack.com/en/core/Tab5)
- [Official Espressif Tab5 BSP](https://github.com/espressif/esp-bsp/tree/fb5714e02cf4289d6f092f817a7ef1e0b72a49ed/bsp/m5stack_tab5)
- [Official display example defaults](https://github.com/espressif/esp-bsp/blob/fb5714e02cf4289d6f092f817a7ef1e0b72a49ed/examples/display/sdkconfig.bsp.m5stack_tab5)
- [ESP-IDF v5.5.2](https://github.com/espressif/esp-idf/releases/tag/v5.5.2)

The vendored BSP's `src/bsp_display.c` probes touch hardware to distinguish
ILI9881C + GT911, ST7123 and ST7121, and selects the corresponding initialization
sequence. Unknown hardware fails initialization. No custom pin assignments or
register tables were invented in the application. The detected type is logged
by the BSP; it is not reported as physically verified in advance.

The P4 uses a C6 wireless coprocessor. Version 1.0.0 initializes the existing
C6 firmware over the documented SDIO pins and provides station networking;
the C6 firmware is not reflashed. Live connection, NTP and certificate-verified
news/weather fetches have been observed on this device.

Battery percentage follows M5Stack M5Unified's Tab5 2S voltage estimate and
is labelled estimated. Current is normalized to positive charging, negative
discharging. Three consistent samples beyond +/-10 mA establish the state.
IOE2 P6/BAT_STAT is not used to infer charging. Normal charger enable on
IOE2 P7 and active-low QC enable on IOE2 P5 follow the manufacturer's initialization:
drive P5 low, wait 50 ms, then drive P7 high. Both controls are push-pull with
internal pulls disabled. Previously only P7 was configured, leaving P5 at the
expander reset configuration. All charger setup calls now check errors, which
appear in the startup log, power screen and USB `status` output. This matches
[M5Stack's official HAL](https://github.com/m5stack/M5Tab5-UserDemo/blob/main/platforms/tab5/main/hal/hal_esp32.cpp)
and its BSP's `bsp_set_charge_qc_en` / `bsp_set_charge_en` functions.
Physical charging with this correction still requires verification; a successful
initialization does not prove current is flowing into the battery. The percentage is not a
coulomb-counter or a pack-specific bench calibration.

The BSP backlight clock source is locally pinned to LEDC_USE_PLL_DIV_CLK.
Camera XCLK uses the same source on a separate timer/channel, resolving the
ESP32-P4 shared-clock conflict found in live testing. The camera uses the
manufacturer's GPIO36 24 MHz XCLK and upstream SC202CS detection. Newer sensor
revisions require a matching upstream sensor driver rather than guessed IDs.

Software rotation uses partial draw buffers and a PSRAM-backed display
framebuffer. Tearing avoidance and frame-rate/touch-latency measurements are
not claimed. Those need physical testing and later optimization.
