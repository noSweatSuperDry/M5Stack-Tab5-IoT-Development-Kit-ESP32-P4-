#include "app_model.hpp"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include <atomic>

namespace app {
static SemaphoreHandle_t mutex;
static QueueHandle_t queue;
static State current;
static Settings config;
static News headlines;
static Weather forecast;
static std::atomic<Page> current_page{Page::Dashboard};
void init() {
    mutex = xSemaphoreCreateMutex();
    queue = xQueueCreate(16, sizeof(Request));
    configASSERT(mutex && queue);
}
void lock() {
    xSemaphoreTake(mutex, portMAX_DELAY);
}
void unlock() {
    xSemaphoreGive(mutex);
}
State &state() {
    return current;
}
Settings &configuration() {
    return config;
}
News &news() {
    return headlines;
}
Weather &weather() {
    return forecast;
}
State snapshot() {
    Guard g;
    return current;
}
Settings settings() {
    Guard g;
    return config;
}
News news_snapshot() {
    Guard g;
    return headlines;
}
Weather weather_snapshot() {
    Guard g;
    return forecast;
}
void set_page(Page p) {
    current_page = p;
}
Page page() {
    return current_page.load();
}
bool command(Command c, const char *text) {
    Request r{};
    r.command = c;
    if (text)
        snprintf(r.text, sizeof(r.text), "%s", text);
    return xQueueSend(queue, &r, 0) == pdTRUE;
}
bool receive(Request &r, uint32_t ms) {
    return xQueueReceive(queue, &r, pdMS_TO_TICKS(ms)) == pdTRUE;
}
void start_services() {
    const struct {
        TaskFunction_t entry;
        const char *name;
        uint32_t stack;
        UBaseType_t priority;
    } tasks[] = {{settings_task, "settings", 8192, 3},
                 {hardware_task, "sensors_storage", 16384, 4},
                 {network_task, "network", 16384, 3},
                 {content_task, "content", 16384, 2},
                 {audio_task, "audio", 16384, 4},
                 {camera_task, "camera", 16384, 3},
                 {diagnostics_task, "diagnostic_console", 16384, 2}};
    for (auto &t : tasks) {
        if (xTaskCreate(t.entry, t.name, t.stack, nullptr, t.priority, nullptr) != pdPASS)
            ESP_LOGE("app", "Could not start %s", t.name);
    }
}
} // namespace app
