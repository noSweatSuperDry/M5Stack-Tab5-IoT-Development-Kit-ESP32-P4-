#pragma once
#include "battery.hpp"
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <string>
#include <vector>

namespace app {
constexpr int NEWS_LIMIT = 30; // 6 sources x 5 headlines
constexpr const char *VERSION = "1.0.0";
enum class Page {
    Dashboard,
    Reader,
    Motion,
    Audio,
    Camera,
    Power,
    Network,
    Logger,
    RS485,
    Sensors,
    Settings,
    Touch,
    Diagnostics
};
struct SettingsV1 {
    uint32_t version = 1;
    char ssid[33] = "", password[65] = "";
    char location[64] = "Helsinki";
    float latitude = 60.1699f, longitude = 24.9384f;
    char timezone[96] = "EET-2EEST,M3.5.0/3,M10.5.0/4";
    bool hour24 = false, imperial = false;
    uint32_t news_minutes = 30, weather_minutes = 20, sleep_seconds = 300;
    uint32_t sample_ms = 40, log_seconds = 5, baud = 115200;
    uint8_t category_mask = 0x3F;
    char feeds[6][256] = {"https://feeds.bbci.co.uk/news/rss.xml",
                          "https://feeds.bbci.co.uk/news/world/rss.xml",
                          "https://feeds.bbci.co.uk/news/technology/rss.xml",
                          "https://feeds.bbci.co.uk/news/business/rss.xml",
                          "https://feeds.bbci.co.uk/news/science_and_environment/rss.xml",
                          "https://www.theguardian.com/environment/climate-crisis/rss"};
};
// Keep the original blob layouts available for upgrades without losing credentials.
struct SettingsV2 : SettingsV1 {
    bool sound_wake = true;
    uint8_t source_mask = 7;
    SettingsV2() {
        version = 2;
        sleep_seconds = 600;
    }
};
constexpr uint8_t THEME_COUNT = 5;
constexpr uint8_t MOTION_SENSITIVITY_COUNT = 3;
// Gyro magnitude (deg/s) that counts as a pick-up or nudge, per sensitivity level (low, medium, high).
constexpr float MOTION_WAKE_DPS[MOTION_SENSITIVITY_COUNT] = {60.0f, 30.0f, 12.0f};
// News sources: one feed slot each, shown as its own tab after "All" (article category = slot + 1).
// Slot 0 is the user's own feed and starts empty. All URLs return RSS directly (no redirect),
// because the firmware does not follow redirects.
constexpr int SOURCE_COUNT = 6;
constexpr const char *SOURCE_NAMES[SOURCE_COUNT] = {"Custom RSS",          "Helsinki Times", "Yle News (English)",
                                                    "Prothom Alo English", "Google News",    "The Daily Star"};
constexpr const char *SOURCE_TABS[SOURCE_COUNT] = {"Custom", "Helsinki", "Yle", "Prothom Alo", "Google", "Daily Star"};
constexpr const char *DEFAULT_FEEDS[SOURCE_COUNT] = {
    "",
    "https://www.helsinkitimes.com/?format=feed&type=rss",
    "https://yle.fi/rss/news",
    "https://en.prothomalo.com/stories.rss",
    "https://news.google.com/rss?hl=en-US&gl=US&ceid=US:en",
    "https://www.thedailystar.net/taxonomy/term/107/rss.xml", // front page
};
constexpr unsigned HEADLINES_PER_SOURCE = 5;
// Version 4 has the same layout as version 3; it marks the switch to the source list above.
struct Settings : SettingsV2 {
    uint8_t theme = 0;
    bool motion_wake = true;
    uint8_t motion_sensitivity = 1;
    uint32_t motion_wake_seconds = 60;
    Settings() {
        version = 4;
        use_default_feeds();
    }
    void use_default_feeds() {
        for (int i = 0; i < SOURCE_COUNT; ++i)
            snprintf(feeds[i], sizeof(feeds[i]), "%s", DEFAULT_FEEDS[i]);
        category_mask = 0x3F;
    }
};
struct Article {
    std::string title, summary, publisher, published, url;
    uint8_t category = 0;
};
struct News {
    std::vector<Article> articles;
    time_t fetched = 0;
    uint32_t generation = 0;
    bool loading = false, stale = true;
    char error[96] = "Waiting for Wi-Fi";
};
struct Weather {
    bool valid = false, loading = false, stale = true;
    float temperature = 0, humidity = 0, wind = 0, high[2]{}, low[2]{};
    int code = 0, daily_code[2]{};
    time_t fetched = 0;
    char error[96] = "Waiting for Wi-Fi";
};
struct State {
    bool connected = false, wifi_ready = false, scanning = false, clock_valid = false, ntp_synced = false;
    int rssi = 0;
    char ip[24] = "--", network[96] = "Starting Wi-Fi", access_points[768] = "No scan yet";
    char ap_ssids[10][33]{};
    int8_t ap_rssi[10]{};
    uint8_t ap_count = 0;
    uint32_t ap_generation = 0;
    char clock[24] = "--:--:--", date[80] = "Clock not synchronized";
    uint32_t disconnects = 0, config_generation = 0;
    bool imu_valid = false;
    float acceleration[3]{}, gyro[3]{};
    uint32_t motion_samples = 0;
    char imu_error[80] = "Initializing BMI270";
    bool power_valid = false;
    float bus_voltage = 0, current = 0, watts = 0;
    int charge_led = -1;
    int battery_level = -1;
    ChargeState charge_state = ChargeState::Unknown;
    bool battery_low = false;
    char power_error[80] = "Initializing INA226";
    bool audio_active = false, audio_valid = false, recording = false;
    float audio_rms = 0, audio_peak = 0;
    int64_t last_sound_us = 0, last_motion_us = 0;
    int16_t waveform[64]{};
    char audio_status[96] = "Tap Start to use the microphone";
    bool camera_active = false, camera_valid = false;
    uint32_t camera_frames = 0;
    char camera_status[96] = "Tap Start for camera preview", qr[512] = "No QR decoded";
    bool sd_mounted = false, logging = false;
    uint32_t logged_rows = 0;
    char storage[128] = "microSD not mounted", last_file[96] = "No file saved";
    uint32_t rx_bytes = 0, tx_bytes = 0;
    char rs485[512] = "RS-485 ready; 8N1", external[512] = "Tap Scan (Grove: SDA 53, SCL 54)";
    bool external_valid = false, light_valid = false;
    float external_temperature = 0, external_humidity = 0, lux = 0;
    uint32_t health_seconds = 0, free_internal = 0, min_internal = 0;
    char settings_status[96] = "Settings ready";
};
void init();
void lock();
void unlock();
State &state();
News &news();
Weather &weather();
Settings &configuration();
struct Guard {
    Guard() {
        lock();
    }
    ~Guard() {
        unlock();
    }
};
State snapshot();
Settings settings();
Weather weather_snapshot();
News news_snapshot();
bool validate_settings(const Settings &s, std::string &error);
bool decode_settings(const void *data, size_t size, Settings &out);
time_t calendar_utc(const tm &calendar);
void load_settings();
bool save_settings(const Settings &s);
void settings_task(void *);
void set_page(Page page);
Page page();
enum class Command {
    ScanWifi,
    Reconnect,
    Refresh,
    RefreshNews,
    MountSD,
    ToggleLog,
    ScanSensors,
    SendRS485,
    AudioStart,
    AudioStop,
    Record,
    Tone,
    CameraStart,
    CameraStop,
    Capture
};
bool command(Command command, const char *text = nullptr);
struct Request {
    Command command;
    char text[256];
};
bool receive(Request &request, uint32_t timeout_ms);
void start_services();
void network_task(void *);
void content_task(void *);
void hardware_task(void *);
void audio_task(void *);
void camera_task(void *);
void diagnostics_task(void *);
void network_request(Command c);
void content_refresh();
void content_refresh_news();
void audio_request(Command c);
void camera_request(Command c);
bool camera_copy(uint16_t *pixels, size_t count, uint32_t &generation);
void rtc_init();
bool rtc_load();
bool rtc_save(time_t utc);
void cache_load();
void cache_save();
bool storage_mount();
bool storage_write(const char *name, const void *data, size_t size);
const char *weather_description(int code);
std::vector<Article> parse_feed(const std::string &xml, uint8_t category, std::string &error);
bool parse_weather(const std::string &json, Weather &weather, std::string &error);
std::string plain_text(const std::string &html, size_t maximum);
} // namespace app
