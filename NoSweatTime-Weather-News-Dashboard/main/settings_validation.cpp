#include "app_model.hpp"
#include <cmath>
#include <cstring>
namespace app {
time_t calendar_utc(const tm &t) {
    const int year = t.tm_year + 1900;
    auto leap = [](int y) { return y % 4 == 0 && (y % 100 != 0 || y % 400 == 0); };
    static constexpr int days_in_month[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (year < 1970 || year > 2099 || t.tm_mon < 0 || t.tm_mon > 11 || t.tm_mday < 1 || t.tm_hour < 0 ||
        t.tm_hour > 23 || t.tm_min < 0 || t.tm_min > 59 || t.tm_sec < 0 || t.tm_sec > 59)
        return -1;
    if (t.tm_mday > days_in_month[t.tm_mon] + (t.tm_mon == 1 && leap(year)))
        return -1;
    int64_t days = 0;
    for (int y = 1970; y < year; ++y)
        days += leap(y) ? 366 : 365;
    for (int month = 0; month < t.tm_mon; ++month)
        days += days_in_month[month] + (month == 1 && leap(year));
    days += t.tm_mday - 1;
    return days * 86400 + t.tm_hour * 3600 + t.tm_min * 60 + t.tm_sec;
}
bool decode_settings(const void *data, size_t size, Settings &out) {
    if (!data || size < sizeof(uint32_t))
        return false;
    uint32_t version;
    memcpy(&version, data, sizeof(version));
    Settings stored;
    // Copy older blobs through a temporary: derived fields may live in a base's tail padding,
    // so a raw memcpy into the base subobject could overwrite them.
    if (version == 1 && size == sizeof(SettingsV1)) {
        SettingsV1 old;
        memcpy(&old, data, size);
        static_cast<SettingsV1 &>(stored) = old;
        stored.sound_wake = false;
        stored.source_mask = 7;
    } else if (version == 2 && size == sizeof(SettingsV2)) {
        // New v3 fields keep their defaults: Midnight theme, motion wake for 60 s.
        SettingsV2 old;
        memcpy(&old, data, size);
        static_cast<SettingsV2 &>(stored) = old;
    } else if ((version == 3 || version == 4) && size == sizeof(Settings)) {
        memcpy(&stored, data, size);
    } else {
        return false;
    }
    if (version < 4) {
        // v4 replaced the BBC/Guardian category feeds with the six news sources; everything
        // else (Wi-Fi, location, display, ...) carries over.
        stored.use_default_feeds();
        stored.version = 4;
    }
    std::string error;
    if (!validate_settings(stored, error))
        return false;
    out = stored;
    return true;
}
bool validate_settings(const Settings &s, std::string &error) {
    auto terminated = [](const char *text, size_t size) { return memchr(text, 0, size) != nullptr; };
    if (s.version != 4 || (s.source_mask & ~7) || s.theme >= THEME_COUNT ||
        s.motion_sensitivity >= MOTION_SENSITIVITY_COUNT || !terminated(s.ssid, sizeof(s.ssid)) ||
        !terminated(s.password, sizeof(s.password)) || !terminated(s.location, sizeof(s.location)) ||
        !terminated(s.timezone, sizeof(s.timezone))) {
        error = "Invalid settings format";
        return false;
    }
    if (!std::isfinite(s.latitude) || !std::isfinite(s.longitude) || s.latitude < -90 || s.latitude > 90 ||
        s.longitude < -180 || s.longitude > 180) {
        error = "Latitude -90..90; longitude -180..180";
        return false;
    }
    if (s.news_minutes < 5 || s.news_minutes > 1440 || s.weather_minutes < 15 || s.weather_minutes > 1440 ||
        s.sleep_seconds > 86400 || s.sample_ms < 20 || s.sample_ms > 2000 || s.log_seconds < 1 ||
        s.log_seconds > 3600 || s.baud < 1200 || s.baud > 1000000 || s.motion_wake_seconds < 10 ||
        s.motion_wake_seconds > 3600) {
        error = "Intervals or baud rate out of range";
        return false;
    }
    if (!s.timezone[0] || !s.location[0] || !(s.category_mask & 63)) {
        error = "Location, timezone and one news source required";
        return false;
    }
    for (auto &feed : s.feeds)
        if (!terminated(feed, sizeof(feed)) || (feed[0] && strncmp(feed, "https://", 8) != 0)) {
            error = "Feeds must use HTTPS";
            return false;
        }
    error.clear();
    return true;
}
} // namespace app
