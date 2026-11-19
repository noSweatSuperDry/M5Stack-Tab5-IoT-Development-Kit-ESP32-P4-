#include "app_model.hpp"
#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_spiffs.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <memory>
#include <sys/stat.h>
namespace app {
static std::atomic<bool> refresh{false};
static std::atomic<bool> refresh_news{false};
static bool cache_ready = false;
void content_refresh() {
    refresh = true;
}
void content_refresh_news() {
    refresh_news = true;
}
struct Response {
    std::string body;
    bool overflow = false;
};
static esp_err_t http_event(esp_http_client_event_t *event) {
    auto *r = static_cast<Response *>(event->user_data);
    if (event->event_id == HTTP_EVENT_ON_DATA) {
        if (r->body.size() + event->data_len > 192 * 1024) {
            r->overflow = true;
            return ESP_ERR_NO_MEM;
        }
        r->body.append(static_cast<const char *>(event->data), event->data_len);
    }
    if (event->event_id == HTTP_EVENT_REDIRECT) {
        // Every redirect must remain HTTPS; automatic redirects are disabled.
        return ESP_FAIL;
    }
    return ESP_OK;
}
static bool fetch(const char *url, std::string &body, std::string &error) {
    if (strncmp(url, "https://", 8)) {
        error = "HTTPS required";
        return false;
    }
    Response response;
    esp_http_client_config_t config{};
    config.url = url;
    config.timeout_ms = 12000;
    config.crt_bundle_attach = esp_crt_bundle_attach;
    config.event_handler = http_event;
    config.user_data = &response;
    config.disable_auto_redirect = true;
    config.buffer_size = 2048;
    config.user_agent = "NoSweatSuperDry/1.0";
    auto client = esp_http_client_init(&config);
    if (!client) {
        error = "HTTPS allocation failed";
        return false;
    }
    esp_http_client_set_header(client, "Accept-Encoding", "identity");
    esp_http_client_set_header(client, "Cache-Control", "no-cache");
    auto err = esp_http_client_perform(client);
    int status = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);
    if (err != ESP_OK || status != 200 || response.overflow) {
        char b[96];
        snprintf(b, sizeof(b), "HTTPS %d: %s", status,
                 response.overflow ? "Response too large" : esp_err_to_name(err));
        error = b;
        return false;
    }
    body = std::move(response.body);
    return true;
}
static void write_cache(const char *path, const std::string &text) {
    if (!cache_ready)
        return;
    std::string temporary = std::string(path) + ".tmp";
    FILE *f = fopen(temporary.c_str(), "wb");
    if (!f)
        return;
    bool ok = fwrite(text.data(), 1, text.size(), f) == text.size();
    ok = fclose(f) == 0 && ok;
    if (ok)
        rename(temporary.c_str(), path);
}
static std::string read_cache(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f)
        return {};
    fseek(f, 0, SEEK_END);
    long length = ftell(f);
    rewind(f);
    if (length <= 0 || length > 192 * 1024) {
        fclose(f);
        return {};
    }
    std::string text(length, '\0');
    if (fread(text.data(), 1, text.size(), f) != text.size())
        text.clear();
    fclose(f);
    return text;
}
void cache_load() {
    esp_vfs_spiffs_conf_t config{};
    config.base_path = "/cache";
    config.partition_label = "storage";
    config.max_files = 4;
    config.format_if_mount_failed = true;
    cache_ready = esp_vfs_spiffs_register(&config) == ESP_OK;
    if (!cache_ready)
        return;
    std::string cached = read_cache("/cache/news.json");
    cJSON *root = cJSON_Parse(cached.c_str());
    if (root) {
        News n;
        auto *stamp = cJSON_GetObjectItem(root, "fetched");
        if (cJSON_IsNumber(stamp))
            n.fetched = stamp->valuedouble;
        cJSON *a = nullptr;
        cJSON_ArrayForEach(a, cJSON_GetObjectItem(root, "articles")) {
            if (n.articles.size() >= NEWS_LIMIT)
                break;
            auto text = [&](const char *key, size_t limit) {
                auto *v = cJSON_GetObjectItem(a, key);
                return cJSON_IsString(v) ? std::string(v->valuestring).substr(0, limit) : std::string{};
            };
            Article item;
            item.title = text("title", 190);
            item.summary = text("summary", 1200);
            item.publisher = text("publisher", 64);
            item.published = text("published", 64);
            item.url = text("url", 512);
            auto *category = cJSON_GetObjectItem(a, "category");
            item.category = cJSON_IsNumber(category) ? std::clamp(category->valueint, 0, 5) : 0;
            if (!item.title.empty())
                n.articles.push_back(std::move(item));
        }
        n.generation = 1;
        snprintf(n.error, sizeof(n.error), "Offline cache");
        {
            Guard g;
            news() = std::move(n);
        }
        cJSON_Delete(root);
    }
    cached = read_cache("/cache/weather.json");
    Weather w;
    std::string error;
    if (parse_weather(cached, w, error)) {
        root = cJSON_Parse(cached.c_str());
        auto *stamp = cJSON_GetObjectItem(root, "cached_at");
        if (cJSON_IsNumber(stamp))
            w.fetched = stamp->valuedouble;
        cJSON_Delete(root);
        w.valid = true;
        w.stale = true;
        snprintf(w.error, sizeof(w.error), "Offline cache");
        Guard g;
        weather() = w;
    }
}
void cache_save() {
    News n = news_snapshot();
    cJSON *root = cJSON_CreateObject();
    cJSON_AddNumberToObject(root, "fetched", n.fetched);
    auto *array = cJSON_AddArrayToObject(root, "articles");
    for (auto &a : n.articles) {
        auto *o = cJSON_CreateObject();
        cJSON_AddStringToObject(o, "title", a.title.c_str());
        cJSON_AddStringToObject(o, "summary", a.summary.c_str());
        cJSON_AddStringToObject(o, "publisher", a.publisher.c_str());
        cJSON_AddStringToObject(o, "published", a.published.c_str());
        cJSON_AddStringToObject(o, "url", a.url.c_str());
        cJSON_AddNumberToObject(o, "category", a.category);
        cJSON_AddItemToArray(array, o);
    }
    char *text = cJSON_PrintUnformatted(root);
    if (text) {
        write_cache("/cache/news.json", text);
        cJSON_free(text);
    }
    cJSON_Delete(root);
}
void content_task(void *) {
    cache_load();
    int64_t next_news = 0, next_weather = 0;
    uint32_t generation = UINT32_MAX;
    while (true) {
        auto st = snapshot();
        auto config = settings();
        auto now = esp_timer_get_time();
        if (refresh.exchange(false) || st.config_generation != generation) {
            next_news = next_weather = 0;
            generation = st.config_generation;
        }
        if (refresh_news.exchange(false))
            next_news = 0;
        if (!st.connected || !st.clock_valid) {
            next_news = next_weather = 0;
            Guard g;
            news().stale = true;
            weather().stale = true;
            if (!st.connected) {
                snprintf(news().error, sizeof(news().error), "Offline; connect Wi-Fi");
                snprintf(weather().error, sizeof(weather().error), "Offline; connect Wi-Fi");
            }
        } else {
            if (now >= next_weather) {
                {
                    Guard g;
                    weather().loading = true;
                }
                char url[640];
                snprintf(url, sizeof(url),
                         "https://api.open-meteo.com/v1/"
                         "forecast?latitude=%.5f&longitude=%.5f&current=temperature_2m,relative_humidity_2m,"
                         "weather_code,wind_speed_10m&daily=temperature_2m_max,temperature_2m_min,weather_"
                         "code&forecast_days=2&timezone=auto",
                         config.latitude, config.longitude);
                std::string body, error;
                Weather w;
                bool ok = fetch(url, body, error) && parse_weather(body, w, error);
                if (ok) {
                    w.valid = true;
                    w.stale = false;
                    w.fetched = time(nullptr);
                    w.error[0] = 0;
                    {
                        Guard g;
                        weather() = w;
                    }
                    cJSON *json = cJSON_Parse(body.c_str());
                    if (json) {
                        cJSON_AddNumberToObject(json, "cached_at", w.fetched);
                        char *text = cJSON_PrintUnformatted(json);
                        if (text) {
                            write_cache("/cache/weather.json", text);
                            cJSON_free(text);
                        }
                        cJSON_Delete(json);
                    }
                } else {
                    Guard g;
                    weather().stale = true;
                    snprintf(weather().error, sizeof(weather().error), "%s", error.c_str());
                }
                {
                    Guard g;
                    weather().loading = false;
                }
                next_weather = esp_timer_get_time() + (ok ? config.weather_minutes * 60LL : 30LL) * 1000000;
            }
            if (now >= next_news) {
                {
                    Guard g;
                    news().loading = true;
                }
                News fresh;
                std::string failure;
                bool any = false;
                for (uint8_t source = 0; source < SOURCE_COUNT; ++source) {
                    // Give the idle task CPU time between publisher requests and XML parses.
                    vTaskDelay(pdMS_TO_TICKS(20));
                    const char *url = config.feeds[source];
                    if (!(config.category_mask & (1 << source)) || !url[0])
                        continue; // switched off, or the custom slot has no URL yet
                    std::string body, error;
                    if (!fetch(url, body, error)) {
                        failure = std::string(SOURCE_NAMES[source]) + ": " + error;
                        continue;
                    }
                    // Tab 0 is "All"; source N is tab N + 1.
                    auto articles = parse_feed(body, uint8_t(source + 1), error);
                    if (articles.empty()) {
                        failure = std::string(SOURCE_NAMES[source]) + ": " + error;
                        continue;
                    }
                    // Known publisher feeds carry long channel titles ("Helsinki Times - Helsinki Times");
                    // label them with the source name. Google News items keep their own publisher.
                    if (source != 0 && source != 4 && strcmp(url, DEFAULT_FEEDS[source]) == 0)
                        for (auto &a : articles)
                            a.publisher = SOURCE_NAMES[source];
                    any = true;
                    unsigned added = 0;
                    for (auto &a : articles) {
                        if (std::any_of(fresh.articles.begin(), fresh.articles.end(), [&](const Article &b) {
                                return a.title == b.title || (!a.url.empty() && a.url == b.url);
                            }))
                            continue;
                        fresh.articles.push_back(std::move(a));
                        if (++added == HEADLINES_PER_SOURCE || fresh.articles.size() >= NEWS_LIMIT)
                            break;
                    }
                }
                if (any) {
                    fresh.fetched = time(nullptr);
                    fresh.stale = !failure.empty();
                    snprintf(fresh.error, sizeof(fresh.error), "%s",
                             failure.empty() ? "Latest RSS headlines; not popularity-ranked"
                                             : failure.c_str());
                    {
                        Guard g;
                        fresh.generation = news().generation + 1;
                        news() = std::move(fresh);
                    }
                    cache_save();
                } else {
                    Guard g;
                    news().stale = true;
                    snprintf(news().error, sizeof(news().error), "%s",
                             failure.empty() ? "No enabled feeds" : failure.c_str());
                }
                {
                    Guard g;
                    news().loading = false;
                }
                // Schedule from fetch start; slow publishers do not lengthen the 30-minute cadence.
                next_news = now + 30 * 60LL * 1000000;
            }
        }
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
} // namespace app
