#pragma once
#include "lvgl.h"

// Draws a WMO weather-code icon from plain LVGL shapes into `box` (cleared first).
// `size` is the icon edge in pixels; `background` is used to cut the crescent moon.
void weather_icon_draw(lv_obj_t *box, int wmo_code, bool day, int size, lv_color_t background);

// Short English description of a WMO weather code.
const char *weather_text(int wmo_code);
