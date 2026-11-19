#include "app_model.hpp"
#include "display_activity.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>
int main() {
    std::string error;
    auto articles = app::parse_feed(
        R"(<rss><channel><title>Publisher &amp; Partner</title><item><title>A &amp; B</title><description><![CDATA[<p>Readable <b>summary</b></p>]]></description><link>https://example.com/a</link></item><item><title>A &amp; B</title><link>https://example.com/a</link></item></channel></rss>)",
        2, error);
    assert(error.empty() && articles.size() == 1 && articles[0].title == "A & B" &&
           articles[0].category == 2 && articles[0].summary.find("<") == std::string::npos);
    articles = app::parse_feed(
        R"(<feed xmlns="http://www.w3.org/2005/Atom"><title>Atom</title><entry><title>Story</title><summary>Body</summary><link href="https://example.com/story"/><updated>2026-11-14T00:00:00Z</updated></entry></feed>)",
        1, error);
    assert(articles.size() == 1 && articles[0].url == "https://example.com/story");
    assert(app::parse_feed("<rss><broken>", 0, error).empty() && !error.empty());
    assert(app::parse_feed(std::string(200 * 1024, 'a'), 0, error).empty());
    articles = app::parse_feed(
        R"(<rss><channel><title>Google News</title><item><title>Bangladesh story</title><source url="https://example.com">Daily Star</source><link>https://news.google.com/rss/articles/test</link></item></channel></rss>)",
        0, error);
    assert(articles.size() == 1 && articles[0].publisher == "Daily Star");
    app::DisplayActivity display;
    assert(display.on(1000000, 600, true, false, 0));
    assert(!display.on(601000000, 600, true, false, 0));
    assert(display.on(602000000, 600, true, false, 602000000));
    assert(display.on(1201000000, 600, true, false, 602000000));
    assert(!display.on(1202000000, 600, true, false, 602000000));
    assert(display.on(1203000000, 600, true, true, 602000000));
    assert(display.on(1803000000, 0, false, false, 0));
    assert(display.on(999999999999LL, 0, false, false, 0));
    assert(display.on(1000000000000LL, 10, false, false, 0));
    assert(!display.on(1000010000000LL, 10, false, false, 1000010000000LL));
    // Gyro wake keeps the screen lit for its own window after the touch timeout has passed.
    app::DisplayActivity motion;
    assert(motion.on(1000000, 60, false, false, 0, 30, 0));
    assert(!motion.on(70000000, 60, false, false, 0, 30, 0));
    assert(motion.on(71000000, 60, false, false, 0, 30, 70500000));
    assert(motion.on(100000000, 60, false, false, 0, 30, 70500000));
    assert(!motion.on(101000000, 60, false, false, 0, 30, 70500000));
    assert(!motion.on(101000000, 60, false, false, 0, 0, 100900000));
    const float still[3] = {0.5f, -0.3f, 0.2f}, nudge[3] = {20.0f, 5.0f, -8.0f};
    assert(!app::motion_detected(still, app::MOTION_WAKE_DPS[2]));
    assert(app::motion_detected(nudge, app::MOTION_WAKE_DPS[2]));
    assert(!app::motion_detected(nudge, app::MOTION_WAKE_DPS[0]));
    app::Weather weather;
    const std::string valid =
        R"({"current":{"temperature_2m":2.5,"relative_humidity_2m":90,"wind_speed_10m":12,"weather_code":3},"daily":{"temperature_2m_max":[5,6],"temperature_2m_min":[-2,-3],"weather_code":[2,61]}})";
    assert(app::parse_weather(valid, weather, error) && weather.temperature == 2.5 && weather.high[1] == 6 &&
           weather.daily_code[1] == 61);
    assert(!app::parse_weather(R"({"current":{"temperature_2m":null}})", weather, error));
    assert(!app::parse_weather("not-json", weather, error));
    app::Settings settings;
    assert(app::validate_settings(settings, error));
    assert(settings.version == 3 && settings.source_mask == 7 && settings.theme == 0 && settings.motion_wake);
    app::SettingsV1 legacy;
    snprintf(legacy.ssid, sizeof(legacy.ssid), "saved-network");
    legacy.sleep_seconds = 0;
    app::Settings upgraded;
    assert(app::decode_settings(&legacy, sizeof(legacy), upgraded));
    assert(upgraded.version == 3 && upgraded.sleep_seconds == 0 && !upgraded.sound_wake &&
           upgraded.source_mask == 7 && std::string(upgraded.ssid) == "saved-network");
    app::SettingsV2 previous;
    snprintf(previous.ssid, sizeof(previous.ssid), "v2-network");
    previous.source_mask = 5;
    previous.sound_wake = false;
    assert(app::decode_settings(&previous, sizeof(previous), upgraded));
    assert(upgraded.version == 3 && upgraded.source_mask == 5 && !upgraded.sound_wake &&
           std::string(upgraded.ssid) == "v2-network" && upgraded.theme == 0 && upgraded.motion_wake &&
           upgraded.motion_wake_seconds == 60);
    assert(!app::decode_settings(&previous, sizeof(previous) - 1, upgraded));
    legacy.sleep_seconds = 300;
    assert(app::decode_settings(&legacy, sizeof(legacy), upgraded) && upgraded.sleep_seconds == 300);
    assert(app::decode_settings(&settings, sizeof(settings), upgraded) && upgraded.sound_wake);
    assert(!app::decode_settings(&settings, sizeof(settings) - 1, upgraded));
    settings.version = 99;
    assert(!app::decode_settings(&settings, sizeof(settings), upgraded));
    settings = {};
    settings.source_mask = 128;
    assert(!app::validate_settings(settings, error));
    settings = {};
    settings.theme = app::THEME_COUNT;
    assert(!app::validate_settings(settings, error));
    settings = {};
    settings.motion_wake_seconds = 5;
    assert(!app::validate_settings(settings, error));
    settings = {};
    settings.motion_sensitivity = 3;
    assert(!app::validate_settings(settings, error));
    settings = {};
    settings.latitude = NAN;
    assert(!app::validate_settings(settings, error));
    settings = {};
    settings.weather_minutes = 1;
    assert(!app::validate_settings(settings, error));
    settings = {};
    snprintf(settings.feeds[0], sizeof(settings.feeds[0]), "http://insecure.test/feed");
    assert(!app::validate_settings(settings, error));
    settings = {};
    settings.category_mask = 0;
    assert(!app::validate_settings(settings, error));
    tm t{};
    t.tm_year = 70;
    t.tm_mon = 0;
    t.tm_mday = 1;
    assert(app::calendar_utc(t) == 0);
    t.tm_year = 124;
    t.tm_mon = 1;
    t.tm_mday = 29;
    assert(app::calendar_utc(t) == 1709164800);
    t.tm_year = 123;
    assert(app::calendar_utc(t) == -1);
    t = {};
    t.tm_year = 126;
    t.tm_mon = 10;
    t.tm_mday = 14;
    assert(app::calendar_utc(t) == 1794614400);
    assert(app::battery_percent(false, 7.7f) == -1);
    assert(app::battery_percent(true, NAN) == -1);
    assert(app::battery_percent(true, 12) == -1);
    assert(app::battery_percent(true, 6.6f) == 0);
    assert(app::battery_percent(true, 8.4f) == 100);
    assert(app::battery_percent(true, 7.746f) == 71);
    app::BatteryMonitor monitor;
    for (int i = 0; i < 3; ++i)
        monitor.sample(true, 7.7f, .2f);
    assert(monitor.charge == app::ChargeState::Charging && !monitor.low);
    for (int i = 0; i < 6; ++i)
        monitor.sample(true, 6.8f, -.1f);
    assert(monitor.charge == app::ChargeState::Discharging && monitor.low);
    monitor.sample(true, 7.1f, -.1f);
    assert(!monitor.low);
    monitor.sample(false, 0, 0);
    assert(monitor.percent == -1 && !monitor.low);
    assert(app::plain_text("ab\xE2\x82\xAC", 4) == "ab");
    assert(app::plain_text("ab\xE2\x82\xAC", 5) == "ab\xE2\x82\xAC");
    puts("PASS: RSS/Atom, deduplication, HTML/UTF-8, weather/null JSON, settings, UTC/leap dates, battery "
         "estimate/debounce/low recovery");
}
