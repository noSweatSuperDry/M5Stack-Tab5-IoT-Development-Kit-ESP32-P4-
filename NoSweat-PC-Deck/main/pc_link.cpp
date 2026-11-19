#include "pc_link.hpp"
#include "base64.hpp"
#include "cJSON.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include <cstdio>
#include <cstring>

namespace pclink {
namespace {

constexpr const char *TAG = "pclink";
constexpr const char *FIRMWARE_VERSION = "1.0.0";
constexpr int64_t OFFLINE_AFTER_US = 6 * 1000000LL; // the agent pings every 2 s
constexpr size_t MAX_LINE_BYTES = 4096;

SemaphoreHandle_t state_mutex;
SemaphoreHandle_t tx_mutex;

struct State {
    int64_t last_rx_us = 0;
    bool time_valid = false;
    int64_t time_base_local = 0; // PC local time (seconds) at time_base_us
    int64_t time_base_us = 0;
    bool clock_24h = true;
    int volume = -1;
    bool muted = false;
    char audio_device[48] = "";
    uint32_t volume_gen = 0, weather_gen = 0, apps_gen = 1, icons_gen = 0;
    Weather weather{};
    App apps[MAX_APPS]{};
    int app_count = 0;
    Launch launch{};
} state;

// Icon transfer: chunks are assembled in `incoming` (rx task only); a finished icon is copied
// into `ready` under the state mutex so the UI can copy it out.
struct IconSlot {
    uint8_t *incoming = nullptr, *ready = nullptr;
    int width = 0, height = 0;         // of `incoming`
    size_t expected = 0, received = 0; // bytes of `incoming`
    int ready_width = 0, ready_height = 0;
    bool ready_valid = false;
} icons[MAX_APPS];

struct Lock {
    Lock() { xSemaphoreTake(state_mutex, portMAX_DELAY); }
    ~Lock() { xSemaphoreGive(state_mutex); }
};

void copy_string(char *dst, size_t size, const cJSON *item) {
    if (cJSON_IsString(item) && item->valuestring)
        snprintf(dst, size, "%s", item->valuestring);
}

double number(const cJSON *obj, const char *key, double fallback) {
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(obj, key);
    return cJSON_IsNumber(item) ? item->valuedouble : fallback;
}

bool boolean(const cJSON *obj, const char *key, bool fallback) {
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(obj, key);
    return cJSON_IsBool(item) ? cJSON_IsTrue(item) : fallback;
}

uint32_t parse_color(const cJSON *item, uint32_t fallback) {
    if (!cJSON_IsString(item) || !item->valuestring)
        return fallback;
    const char *s = item->valuestring;
    if (*s == '#')
        ++s;
    char *end = nullptr;
    unsigned long value = strtoul(s, &end, 16);
    return (end && *end == 0 && strlen(s) == 6) ? uint32_t(value) : fallback;
}

void send_line(const char *json) {
    char line[256];
    int n = snprintf(line, sizeof(line), "@@%s\n", json);
    if (n <= 0 || n >= int(sizeof(line)))
        return;
    xSemaphoreTake(tx_mutex, portMAX_DELAY);
    // Short timeout: if no PC program is reading the port, drop rather than stall the UI.
    usb_serial_jtag_write_bytes(line, n, pdMS_TO_TICKS(20));
    xSemaphoreGive(tx_mutex);
}

void send_hello() {
    char json[96];
    snprintf(json, sizeof(json), "{\"t\":\"hello\",\"fw\":\"%s\",\"apps\":%d}", FIRMWARE_VERSION, MAX_APPS);
    send_line(json);
}

void handle_weather(const cJSON *msg) {
    Weather w{};
    w.valid = true;
    copy_string(w.place, sizeof(w.place), cJSON_GetObjectItemCaseSensitive(msg, "place"));
    const cJSON *unit = cJSON_GetObjectItemCaseSensitive(msg, "unit");
    w.unit = (cJSON_IsString(unit) && unit->valuestring && unit->valuestring[0] == 'F') ? 'F' : 'C';
    snprintf(w.wind_unit, sizeof(w.wind_unit), "km/h");
    copy_string(w.wind_unit, sizeof(w.wind_unit), cJSON_GetObjectItemCaseSensitive(msg, "wind_unit"));
    w.temp = number(msg, "temp", 0);
    w.feels = number(msg, "feels", w.temp);
    w.hi = number(msg, "hi", w.temp);
    w.lo = number(msg, "lo", w.temp);
    w.wind = number(msg, "wind", 0);
    w.humidity = int(number(msg, "humidity", 0));
    w.code = int(number(msg, "code", 0));
    w.day = boolean(msg, "day", true);
    const cJSON *days = cJSON_GetObjectItemCaseSensitive(msg, "days");
    const cJSON *d;
    cJSON_ArrayForEach(d, days) {
        if (w.day_count >= FORECAST_DAYS)
            break;
        Day &day = w.days[w.day_count++];
        copy_string(day.name, sizeof(day.name), cJSON_GetObjectItemCaseSensitive(d, "name"));
        day.code = int(number(d, "code", 0));
        day.hi = number(d, "hi", 0);
        day.lo = number(d, "lo", 0);
    }
    Lock l;
    state.weather = w;
    ++state.weather_gen;
}

void handle_apps(const cJSON *msg) {
    App apps[MAX_APPS]{};
    int count = 0;
    const cJSON *item;
    cJSON_ArrayForEach(item, cJSON_GetObjectItemCaseSensitive(msg, "list")) {
        if (count >= MAX_APPS)
            break;
        App &a = apps[count++];
        copy_string(a.name, sizeof(a.name), cJSON_GetObjectItemCaseSensitive(item, "name"));
        a.color = parse_color(cJSON_GetObjectItemCaseSensitive(item, "color"), 0x3A4656);
        a.available = boolean(item, "ok", true);
    }
    Lock l;
    memcpy(state.apps, apps, sizeof(apps));
    state.app_count = count;
    ++state.apps_gen;
}

// {"t":"icon","i":0,"w":128,"h":128,"n":49152,"off":0,"d":"<base64>"}; "n":0 clears the icon.
void handle_icon(const cJSON *msg) {
    const int i = int(number(msg, "i", -1));
    if (i < 0 || i >= MAX_APPS)
        return;
    IconSlot &slot = icons[i];
    const size_t total = size_t(number(msg, "n", 0));
    if (total == 0) {
        Lock l;
        slot.ready_valid = false;
        ++state.icons_gen;
        return;
    }
    const int w = int(number(msg, "w", 0)), h = int(number(msg, "h", 0));
    const size_t offset = size_t(number(msg, "off", 0));
    const cJSON *data = cJSON_GetObjectItemCaseSensitive(msg, "d");
    if (w <= 0 || h <= 0 || w > ICON_MAX_SIZE || h > ICON_MAX_SIZE || total != size_t(w) * h * 3 ||
        !cJSON_IsString(data))
        return;
    if (!slot.incoming) {
        slot.incoming = static_cast<uint8_t *>(heap_caps_malloc(ICON_MAX_BYTES, MALLOC_CAP_SPIRAM));
        slot.ready = static_cast<uint8_t *>(heap_caps_malloc(ICON_MAX_BYTES, MALLOC_CAP_SPIRAM));
        if (!slot.incoming || !slot.ready)
            return;
    }
    if (offset == 0) {
        slot.width = w;
        slot.height = h;
        slot.expected = total;
        slot.received = 0;
    }
    // Chunks must arrive in order and match the transfer in progress; otherwise drop until offset 0.
    if (offset != slot.received || w != slot.width || h != slot.height || total != slot.expected)
        return;
    const int n = base64_decode(data->valuestring, slot.incoming + offset, total - offset);
    if (n <= 0) {
        slot.expected = 0;
        return;
    }
    slot.received += size_t(n);
    if (slot.received == slot.expected) {
        Lock l;
        memcpy(slot.ready, slot.incoming, total);
        slot.ready_width = w;
        slot.ready_height = h;
        slot.ready_valid = true;
        ++state.icons_gen;
    }
}

void handle_line(char *line) {
    char *start = strstr(line, "@@");
    if (!start)
        return; // not protocol traffic
    cJSON *msg = cJSON_Parse(start + 2);
    if (!msg)
        return;
    const cJSON *type = cJSON_GetObjectItemCaseSensitive(msg, "t");
    const char *t = cJSON_IsString(type) ? type->valuestring : "";
    const int64_t now = esp_timer_get_time();
    bool was_online;
    {
        Lock l;
        was_online = state.last_rx_us && now - state.last_rx_us < OFFLINE_AFTER_US;
        state.last_rx_us = now;
    }
    if (!was_online)
        ESP_LOGW(TAG, "PC agent connected");

    if (strcmp(t, "time") == 0) {
        Lock l;
        state.time_base_local = int64_t(number(msg, "local", 0));
        state.time_base_us = now;
        state.time_valid = state.time_base_local > 1600000000;
        state.clock_24h = boolean(msg, "h24", true);
    } else if (strcmp(t, "vol") == 0) {
        Lock l;
        state.volume = int(number(msg, "level", 0));
        state.muted = boolean(msg, "mute", false);
        copy_string(state.audio_device, sizeof(state.audio_device), cJSON_GetObjectItemCaseSensitive(msg, "dev"));
        ++state.volume_gen;
    } else if (strcmp(t, "wx") == 0) {
        handle_weather(msg);
    } else if (strcmp(t, "apps") == 0) {
        handle_apps(msg);
    } else if (strcmp(t, "icon") == 0) {
        handle_icon(msg);
    } else if (strcmp(t, "launch") == 0) {
        Lock l;
        state.launch.index = int(number(msg, "i", -1));
        state.launch.ok = boolean(msg, "ok", false);
        state.launch.message[0] = 0;
        copy_string(state.launch.message, sizeof(state.launch.message), cJSON_GetObjectItemCaseSensitive(msg, "msg"));
        ++state.launch.seq;
    } else if (strcmp(t, "who") == 0) {
        send_hello();
    } else if (strcmp(t, "ping") == 0) {
        send_line("{\"t\":\"pong\"}"); // lets the PC tell a quiet Tab5 from a missing one
    }
    cJSON_Delete(msg);
}

void rx_task(void *) {
    char *line = static_cast<char *>(heap_caps_malloc(MAX_LINE_BYTES, MALLOC_CAP_SPIRAM));
    uint8_t chunk[256];
    size_t used = 0;
    bool overflow = false;
    int64_t last_hello = 0;
    send_hello();
    while (true) {
        int n = usb_serial_jtag_read_bytes(chunk, sizeof(chunk), pdMS_TO_TICKS(250));
        for (int i = 0; i < n; ++i) {
            char c = char(chunk[i]);
            if (c == '\r')
                continue;
            if (c != '\n') {
                if (used < MAX_LINE_BYTES - 1)
                    line[used++] = c;
                else
                    overflow = true;
                continue;
            }
            line[used] = 0;
            if (!overflow)
                handle_line(line);
            used = 0;
            overflow = false;
        }
        // While nobody is talking to us, announce ourselves so a freshly started agent syncs at once.
        const int64_t now = esp_timer_get_time();
        bool online;
        {
            Lock l;
            online = state.last_rx_us && now - state.last_rx_us < OFFLINE_AFTER_US;
        }
        if (!online && now - last_hello > 3000000) {
            last_hello = now;
            send_hello();
        }
    }
}

} // namespace

void start() {
    state_mutex = xSemaphoreCreateMutex();
    tx_mutex = xSemaphoreCreateMutex();
    // Default tiles until the PC sends its configured list.
    const struct {
        const char *name;
        uint32_t color;
    } defaults[] = {{"Discord", 0x5865F2}, {"Chrome", 0x1A73E8}, {"Steam", 0x2A475E}, {"EA app", 0xF0465A}};
    for (auto &d : defaults) {
        App &a = state.apps[state.app_count++];
        snprintf(a.name, sizeof(a.name), "%s", d.name);
        a.color = d.color;
        a.available = true;
    }
    usb_serial_jtag_driver_config_t config = USB_SERIAL_JTAG_DRIVER_CONFIG_DEFAULT();
    config.rx_buffer_size = 4096;
    config.tx_buffer_size = 2048;
    ESP_ERROR_CHECK(usb_serial_jtag_driver_install(&config));
    usb_serial_jtag_vfs_use_driver();
    xTaskCreatePinnedToCore(rx_task, "pclink", 6144, nullptr, 5, nullptr, 0);
}

Snapshot snapshot() {
    Snapshot s{};
    const int64_t now = esp_timer_get_time();
    Lock l;
    s.connected = state.last_rx_us && now - state.last_rx_us < OFFLINE_AFTER_US;
    s.time_valid = state.time_valid;
    s.local_seconds = state.time_base_local + (now - state.time_base_us) / 1000000;
    s.clock_24h = state.clock_24h;
    s.volume = state.volume;
    s.muted = state.muted;
    memcpy(s.audio_device, state.audio_device, sizeof(s.audio_device));
    s.volume_gen = state.volume_gen;
    s.weather_gen = state.weather_gen;
    s.apps_gen = state.apps_gen;
    s.icons_gen = state.icons_gen;
    s.weather = state.weather;
    memcpy(s.apps, state.apps, sizeof(s.apps));
    s.app_count = state.app_count;
    s.launch = state.launch;
    return s;
}

bool copy_icon(int index, uint8_t *dst, int &width, int &height) {
    if (index < 0 || index >= MAX_APPS)
        return false;
    Lock l;
    const IconSlot &slot = icons[index];
    if (!slot.ready_valid)
        return false;
    width = slot.ready_width;
    height = slot.ready_height;
    memcpy(dst, slot.ready, size_t(width) * height * 3);
    return true;
}

void set_volume(int level) {
    if (level < 0)
        level = 0;
    if (level > 100)
        level = 100;
    {
        Lock l;
        state.volume = level;
        if (level > 0)
            state.muted = false;
    }
    char json[48];
    snprintf(json, sizeof(json), "{\"t\":\"setvol\",\"level\":%d}", level);
    send_line(json);
}

void set_mute(bool muted) {
    {
        Lock l;
        state.muted = muted;
    }
    send_line(muted ? "{\"t\":\"mute\",\"on\":true}" : "{\"t\":\"mute\",\"on\":false}");
}

void launch_app(int index) {
    char json[48];
    snprintf(json, sizeof(json), "{\"t\":\"launch\",\"i\":%d}", index);
    send_line(json);
}

} // namespace pclink
