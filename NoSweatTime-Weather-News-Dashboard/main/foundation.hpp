#pragma once
#include "esp_err.h"
#include <cstdint>

namespace foundation {
struct Snapshot {
    uint32_t free_internal;
    uint32_t minimum_internal;
    uint32_t free_psram;
    uint32_t uptime_seconds;
    uint32_t touches;
    uint32_t saves;
    uint8_t brightness;
    esp_err_t storage_result;
    esp_err_t brightness_result;
};
constexpr uint8_t clamp_brightness(int value) {
    return value < 10 ? 10 : value > 100 ? 100 : static_cast<uint8_t>(value);
}
esp_err_t init();
void start();
bool save_brightness(int value);
bool preview_brightness(int value);
void touch();
Snapshot snapshot();
} // namespace foundation
