#pragma once
// Host stand-in for the Tab5 BSP: only what deck_ui.cpp uses.
typedef int esp_err_t;
esp_err_t bsp_display_brightness_set(int brightness_percent);
