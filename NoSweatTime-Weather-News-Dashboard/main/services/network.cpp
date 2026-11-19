#include "app_model.hpp"
#include "bsp/m5stack_tab5.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <algorithm>
#include <atomic>
#include <cstring>
namespace app {
static std::atomic<bool> scan_requested{true}, reconnect_requested{false};
static std::atomic<int64_t> retry_at{0};
static std::atomic<unsigned> retries{0};
static std::atomic<bool> started{false};
void network_request(Command c) {
    if (c == Command::ScanWifi)
        scan_requested = true;
    if (c == Command::Reconnect)
        reconnect_requested = true;
}
static void events(void *, esp_event_base_t base, int32_t id, void *data) {
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        started = true;
        Guard g;
        state().wifi_ready = true;
    } else if ((base == WIFI_EVENT && id == WIFI_EVENT_STA_STOP) ||
               (base == IP_EVENT && id == IP_EVENT_STA_LOST_IP)) {
        if (base == WIFI_EVENT)
            started = false;
        Guard g;
        state().connected = false;
        state().wifi_ready = started;
        snprintf(state().ip, sizeof(state().ip), "--");
        snprintf(state().network, sizeof(state().network), "Wi-Fi interrupted; recovering");
        retry_at = esp_timer_get_time() + 1000000;
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        auto *event = static_cast<ip_event_got_ip_t *>(data);
        Guard g;
        state().connected = true;
        snprintf(state().ip, sizeof(state().ip), IPSTR, IP2STR(&event->ip_info.ip));
        snprintf(state().network, sizeof(state().network), "Connected");
        retries = 0;
        retry_at = 0;
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        auto *event = static_cast<wifi_event_sta_disconnected_t *>(data);
        Guard g;
        state().connected = false;
        ++state().disconnects;
        snprintf(state().network, sizeof(state().network), "Disconnected (reason %u); reconnecting",
                 event->reason);
        snprintf(state().ip, sizeof(state().ip), "--");
        unsigned attempt = std::min(retries.load(), 5U);
        retries = std::min(attempt + 1, 5U);
        retry_at = esp_timer_get_time() + int64_t(1000000) * (1U << attempt);
    }
}
static esp_err_t connect_config(const Settings &s) {
    wifi_config_t c{};
    memcpy(c.sta.ssid, s.ssid, sizeof(c.sta.ssid));
    memcpy(c.sta.password, s.password, sizeof(c.sta.password));
    c.sta.pmf_cfg.capable = true;
    esp_wifi_disconnect();
    esp_err_t err = esp_wifi_set_config(WIFI_IF_STA, &c);
    if (err == ESP_OK && s.ssid[0])
        err = esp_wifi_connect();
    return err;
}
void network_task(void *) {
    // Retry the failed initialization stage without repeating successful registrations.
    esp_err_t err = ESP_OK;
    for (int stage = 0; stage < 10;) {
        switch (stage) {
        case 0:
            err = bsp_feature_enable(BSP_FEATURE_WIFI, true);
            break;
        case 1:
            err = esp_netif_init();
            break;
        case 2:
            err = esp_event_loop_create_default();
            if (err == ESP_ERR_INVALID_STATE)
                err = ESP_OK;
            break;
        case 3:
            err = esp_netif_create_default_wifi_sta() ? ESP_OK : ESP_ERR_NO_MEM;
            break;
        case 4:
            err = esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, events, nullptr);
            break;
        case 5:
            err = esp_event_handler_register(IP_EVENT, ESP_EVENT_ANY_ID, events, nullptr);
            break;
        case 6: {
            wifi_init_config_t c = WIFI_INIT_CONFIG_DEFAULT();
            err = esp_wifi_init(&c);
            break;
        }
        case 7:
            err = esp_wifi_set_storage(WIFI_STORAGE_RAM);
            break;
        case 8:
            err = esp_wifi_set_mode(WIFI_MODE_STA);
            break;
        case 9:
            err = esp_wifi_start();
            break;
        }
        if (err == ESP_OK) {
            ++stage;
        } else {
            {
                Guard g;
                snprintf(state().network, sizeof(state().network), "Wi-Fi init: %s; retrying",
                         esp_err_to_name(err));
            }
            ESP_LOGW("network", "Wi-Fi init stage %d: %s; retrying", stage, esp_err_to_name(err));
            vTaskDelay(pdMS_TO_TICKS(5000));
        }
    }
    started = true;
    // Keep the hosted C6 radio awake; display timeout affects only the backlight.
    err = esp_wifi_set_ps(WIFI_PS_NONE);
    ESP_LOGI("network", "Wi-Fi power save disabled: %s", esp_err_to_name(err));
    Settings config = settings();
    uint32_t generation = snapshot().config_generation;
    bool apply_config = true;
    int64_t offline_since = esp_timer_get_time(), last_probe = 0;
    retry_at = esp_timer_get_time();
    bool sntp_started = false;
    unsigned ticks = 0;
    while (true) {
        State st = snapshot();
        bool manual_reconnect = reconnect_requested.exchange(false);
        if (st.config_generation != generation || manual_reconnect) {
            generation = st.config_generation;
            Settings next = settings();
            bool changed = strcmp(config.ssid, next.ssid) || strcmp(config.password, next.password);
            config = next;
            if (changed || manual_reconnect) {
                apply_config = true;
                retry_at = esp_timer_get_time();
            }
        }
        const int64_t now = esp_timer_get_time();
        if (st.connected && now - last_probe >= 10000000) {
            last_probe = now;
            wifi_ap_record_t info{};
            if (esp_wifi_sta_get_ap_info(&info) != ESP_OK) {
                Guard g;
                state().connected = false;
                snprintf(state().ip, sizeof(state().ip), "--");
                snprintf(state().network, sizeof(state().network), "Wi-Fi link lost; recovering");
                st.connected = false;
                retry_at = now + 1000000;
            }
        }
        if (st.connected)
            offline_since = now;
        // Also retries immediate API failures, a missing disconnect event and a stopped radio.
        if ((apply_config || !st.connected) && (config.ssid[0] || apply_config) && now >= retry_at.load()) {
            retry_at = now + 30000000;
            if (!started || now - offline_since >= 60000000) {
                esp_wifi_stop();
                err = esp_wifi_set_mode(WIFI_MODE_STA);
                if (err == ESP_OK)
                    err = esp_wifi_start();
                started = err == ESP_OK;
                if (started)
                    esp_wifi_set_ps(WIFI_PS_NONE);
                offline_since = now;
                apply_config = true;
            } else {
                err = ESP_OK;
            }
            if (err == ESP_OK) {
                err = apply_config ? connect_config(config) : esp_wifi_connect();
                if (err == ESP_OK)
                    apply_config = false;
            }
            if (err != ESP_OK) {
                Guard g;
                snprintf(state().network, sizeof(state().network), "Wi-Fi: %s; retrying",
                         esp_err_to_name(err));
                ESP_LOGW("network", "Reconnect: %s", esp_err_to_name(err));
            }
        }
        if (scan_requested.exchange(false)) {
            {
                Guard g;
                state().scanning = true;
            }
            wifi_scan_config_t scan{};
            scan.show_hidden = true;
            err = esp_wifi_scan_start(&scan, true);
            wifi_ap_record_t records[10]{};
            uint16_t count = 10;
            if (err == ESP_OK)
                err = esp_wifi_scan_get_ap_records(&count, records);
            std::string text;
            if (err == ESP_OK)
                for (unsigned i = 0; i < count; ++i) {
                    char row[96];
                    snprintf(row, sizeof(row), "%s  %d dBm  ch %u\n", records[i].ssid, records[i].rssi,
                             records[i].primary);
                    text += row;
                }
            else
                text = esp_err_to_name(err);
            {
                Guard g;
                state().scanning = false;
                state().ap_count = 0;
                if (err == ESP_OK) {
                    for (unsigned i = 0; i < count; ++i) {
                        if (!records[i].ssid[0])
                            continue;
                        bool duplicate = false;
                        for (unsigned j = 0; j < state().ap_count; ++j)
                            if (strcmp(state().ap_ssids[j],
                                       reinterpret_cast<const char *>(records[i].ssid)) == 0)
                                duplicate = true;
                        if (duplicate)
                            continue;
                        unsigned index = state().ap_count++;
                        snprintf(state().ap_ssids[index], 33, "%s", records[i].ssid);
                        state().ap_rssi[index] = records[i].rssi;
                    }
                }
                ++state().ap_generation;
                snprintf(state().access_points, sizeof(state().access_points), "%s",
                         text.empty() ? "No nearby networks" : text.c_str());
            }
        }
        if (st.connected && !sntp_started) {
            esp_sntp_config_t c = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
            c.sync_cb = [](timeval *) {
                Guard g;
                state().ntp_synced = true;
                ESP_LOGI("time", "NTP synchronized");
            };
            err = esp_netif_sntp_init(&c);
            sntp_started = err == ESP_OK;
        }
        if (st.connected && ++ticks % 10 == 0) {
            wifi_ap_record_t info{};
            if (esp_wifi_sta_get_ap_info(&info) == ESP_OK) {
                Guard g;
                state().rssi = info.rssi;
            }
        }
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}
} // namespace app
