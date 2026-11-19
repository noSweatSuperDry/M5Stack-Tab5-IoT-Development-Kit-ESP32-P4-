#include "foundation.hpp"
#include "bsp/m5stack_tab5.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "nvs.h"
#include "nvs_flash.h"

namespace foundation {
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
static Snapshot state{};
static QueueHandle_t commands;
struct BrightnessCommand { uint8_t value; bool persist; };
static constexpr char TAG[] = "foundation";

esp_err_t init() {
    state.brightness = 70;
    // Preserve NVS on error; never erase user settings automatically.
    state.storage_result = nvs_flash_init();
    if (state.storage_result == ESP_OK) {
        nvs_handle_t handle;
        esp_err_t err = nvs_open("dashboard", NVS_READWRITE, &handle);
        if (err == ESP_OK) {
            uint8_t value = 70;
            err = nvs_get_u8(handle, "brightness", &value);
            if (err == ESP_OK)
                state.brightness = clamp_brightness(value);
            if (err != ESP_ERR_NVS_NOT_FOUND)
                state.storage_result = err;
            nvs_close(handle);
        } else
            state.storage_result = err;
    }
    commands = xQueueCreate(1, sizeof(BrightnessCommand));
    return commands ? ESP_OK : ESP_ERR_NO_MEM;
}

static void worker(void *) {
    while (true) {
        BrightnessCommand command;
        if (xQueueReceive(commands, &command, pdMS_TO_TICKS(1000)) == pdTRUE) {
            uint8_t value = command.value;
            esp_err_t backlight = bsp_display_brightness_set(value);
            nvs_handle_t handle;
            esp_err_t err = ESP_OK;
            if (command.persist && (err = nvs_open("dashboard", NVS_READWRITE, &handle)) == ESP_OK) {
                err = nvs_set_u8(handle, "brightness", value);
                if (err == ESP_OK)
                    err = nvs_commit(handle);
                nvs_close(handle);
            }
            portENTER_CRITICAL(&mux);
            if (backlight == ESP_OK)
                state.brightness = value;
            state.brightness_result = backlight;
            state.storage_result = err;
            if (command.persist)
                ++state.saves;
            portEXIT_CRITICAL(&mux);
            if (command.persist || backlight != ESP_OK)
                ESP_LOGI(TAG, "Brightness %u: display=%s, NVS=%s", value, esp_err_to_name(backlight),
                         esp_err_to_name(err));
        }
        const uint32_t internal = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        const uint32_t minimum = heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        const uint32_t psram = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
        const uint32_t uptime = esp_timer_get_time() / 1000000ULL;
        portENTER_CRITICAL(&mux);
        state.free_internal = internal;
        state.minimum_internal = minimum;
        state.free_psram = psram;
        state.uptime_seconds = uptime;
        portEXIT_CRITICAL(&mux);
    }
}

void start() {
    ESP_ERROR_CHECK(bsp_display_brightness_set(state.brightness));
    if (xTaskCreate(worker, "health_settings", 4096, nullptr, 3, nullptr) != pdPASS)
        ESP_ERROR_CHECK(ESP_ERR_NO_MEM);
}
bool save_brightness(int value) {
    BrightnessCommand command{clamp_brightness(value), true};
    return xQueueOverwrite(commands, &command) == pdPASS;
}
bool preview_brightness(int value) {
    BrightnessCommand command{clamp_brightness(value), false};
    return xQueueOverwrite(commands, &command) == pdPASS;
}
void touch() {
    portENTER_CRITICAL(&mux);
    ++state.touches;
    portEXIT_CRITICAL(&mux);
}
Snapshot snapshot() {
    portENTER_CRITICAL(&mux);
    Snapshot copy = state;
    portEXIT_CRITICAL(&mux);
    return copy;
}
} // namespace foundation
