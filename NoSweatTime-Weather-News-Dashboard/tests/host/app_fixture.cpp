#include "app_model.hpp"
#include <cstring>
namespace app {
static State model;
static Settings config;
static News feed;
static Weather forecast;
static Page active = Page::Dashboard;
std::vector<Request> recorded_commands;
void lock() {}
void unlock() {}
State &state() {
    return model;
}
News &news() {
    return feed;
}
Weather &weather() {
    return forecast;
}
Settings &configuration() {
    return config;
}
State snapshot() {
    return model;
}
Settings settings() {
    return config;
}
Weather weather_snapshot() {
    return forecast;
}
News news_snapshot() {
    return feed;
}
void set_page(Page page) {
    active = page;
}
Page page() {
    return active;
}
bool camera_copy(uint16_t *, size_t, uint32_t &) {
    return false;
}
bool command(Command c, const char *text) {
    Request r{};
    r.command = c;
    if (text)
        snprintf(r.text, sizeof(r.text), "%s", text);
    recorded_commands.push_back(r);
    return true;
}
bool save_settings(const Settings &s) {
    std::string error;
    if (!validate_settings(s, error)) {
        snprintf(model.settings_status, sizeof(model.settings_status), "%s", error.c_str());
        return false;
    }
    config = s;
    snprintf(model.settings_status, sizeof(model.settings_status), "Save: ESP_OK");
    return true;
}
void fixture_init() {
    model.ap_count = 2;
    model.ap_generation = 1;
    snprintf(model.ap_ssids[0], 33, "Test access point");
    snprintf(model.ap_ssids[1], 33, "Test mesh network");
    model.ap_rssi[0] = -42;
    model.ap_rssi[1] = -58;
    snprintf(model.clock, sizeof(model.clock), "12:34 PM");
    snprintf(model.date, sizeof(model.date), "Saturday, 14 November 2026");
    model.battery_level = 71;
    model.charge_state = ChargeState::Idle;
    model.imu_valid = true;
    model.acceleration[2] = 1;
    model.motion_samples = 1;
    model.power_valid = true;
    model.bus_voltage = 7.4;
    model.current = -0.2;
    model.watts = -1.48;
    snprintf(model.external, sizeof(model.external), "DESKTOP FIXTURE - no physical sensors");
    forecast.valid = true;
    forecast.stale = true;
    forecast.temperature = 4.5;
    forecast.humidity = 82;
    forecast.wind = 12;
    forecast.code = 3;
    forecast.high[0] = 6;
    forecast.low[0] = 2;
    forecast.high[1] = 5;
    forecast.low[1] = 1;
    for (int i = 0; i < 18; ++i) {
        Article a;
        a.title = "DESKTOP TEST HEADLINE " + std::to_string(i) +
                  ": A realistic long headline wraps across the news card";
        a.summary = "Test-only article summary. This is not live news. It exercises the actual LVGL reader "
                    "layout and navigation.";
        a.publisher = "TEST FIXTURE";
        a.published = "14 Nov 2026 12:00 UTC";
        a.url = "https://example.com/test/" + std::to_string(i);
        a.category = i % 7; // 0 shows only under All; 1..6 are the source tabs
        feed.articles.push_back(a);
    }
    feed.generation = 1;
    feed.fetched = 1794657600;
    snprintf(feed.error, sizeof(feed.error), "DESKTOP FIXTURES / not live news");
}
} // namespace app
