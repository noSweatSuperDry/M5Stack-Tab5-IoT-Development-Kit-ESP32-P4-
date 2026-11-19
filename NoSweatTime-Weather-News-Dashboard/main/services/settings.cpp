#include "app_model.hpp"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "nvs.h"
#include <cstdlib>
#include <cstring>
namespace app {
static QueueHandle_t pending;
void load_settings() {
    pending = xQueueCreate(1, sizeof(Settings));
    configASSERT(pending);
    Settings config;
    nvs_handle_t handle;
    if (nvs_open("dashboard", NVS_READONLY, &handle) == ESP_OK) {
        size_t size = sizeof(Settings);
        std::vector<uint8_t> bytes(sizeof(Settings));
        if (nvs_get_blob(handle, "configuration", bytes.data(), &size) == ESP_OK)
            decode_settings(bytes.data(), size, config);
        nvs_close(handle);
    }
    config.hour24 = false;
    config.news_minutes = 30;
    setenv("TZ", config.timezone, 1);
    tzset();
    Guard g;
    configuration() = config;
}
bool save_settings(const Settings &s) {
    std::string error;
    if (!validate_settings(s, error)) {
        Guard g;
        snprintf(state().settings_status, sizeof(state().settings_status), "%s", error.c_str());
        return false;
    }
    return xQueueOverwrite(pending, &s) == pdTRUE;
}
void settings_task(void *) {
    Settings s;
    while (true) {
        if (xQueueReceive(pending, &s, portMAX_DELAY) != pdTRUE)
            continue;
        nvs_handle_t handle;
        esp_err_t err = nvs_open("dashboard", NVS_READWRITE, &handle);
        if (err == ESP_OK) {
            err = nvs_set_blob(handle, "configuration", &s, sizeof(s));
            if (err == ESP_OK)
                err = nvs_commit(handle);
            nvs_close(handle);
        }
        if (err == ESP_OK) {
            setenv("TZ", s.timezone, 1);
            tzset();
        }
        {
            Guard g;
            snprintf(state().settings_status, sizeof(state().settings_status), "Save: %s",
                     esp_err_to_name(err));
            if (err == ESP_OK) {
                configuration() = s;
                ++state().config_generation;
            }
        }
        ESP_LOGI("settings", "Configuration save: %s", esp_err_to_name(err));
    }
}
} // namespace app
