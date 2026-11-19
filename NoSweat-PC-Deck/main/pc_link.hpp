#pragma once
// PC link: newline-delimited JSON over the USB-C (USB-Serial/JTAG) port.
// Every protocol line starts with "@@" so ESP-IDF log lines on the same port are ignored.
#include <cstddef>
#include <cstdint>

namespace pclink {

constexpr int MAX_APPS = 6;
constexpr int FORECAST_DAYS = 3;

struct App {
    char name[24];
    uint32_t color;
    bool available;
};

struct Day {
    char name[8];
    int code;
    float hi, lo;
};

struct Weather {
    bool valid;
    char place[40];
    char unit; // 'C' or 'F'
    char wind_unit[8];
    float temp, feels, hi, lo, wind;
    int humidity, code;
    bool day;
    Day days[FORECAST_DAYS];
    int day_count;
};

struct Launch {
    uint32_t seq; // increments on each result from the PC
    int index;
    bool ok;
    char message[40];
};

struct Snapshot {
    bool connected;
    bool time_valid;
    int64_t local_seconds; // PC local time, extrapolated with the device timer
    bool clock_24h;
    int volume; // 0..100, -1 until known
    bool muted;
    char audio_device[48];
    uint32_t volume_gen, weather_gen, apps_gen;
    uint32_t icons_gen; // changes whenever an app icon arrives or is cleared
    Weather weather;
    App apps[MAX_APPS];
    int app_count;
    Launch launch;
};

void start();
Snapshot snapshot();

// App icons arrive in LVGL RGB565A8 layout: w*h RGB565 (little-endian), then w*h alpha bytes.
constexpr int ICON_MAX_SIZE = 128;
constexpr size_t ICON_MAX_BYTES = ICON_MAX_SIZE * ICON_MAX_SIZE * 3;
// Copies app `index`'s icon into `dst` (ICON_MAX_BYTES). Returns false if that app has no icon.
bool copy_icon(int index, uint8_t *dst, int &width, int &height);

// Requests to the PC. Safe to call from the LVGL task; they never block for long.
void set_volume(int level);
void set_mute(bool muted);
void launch_app(int index);

} // namespace pclink
