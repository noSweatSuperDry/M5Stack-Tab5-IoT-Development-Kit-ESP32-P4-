#include "app_model.hpp"
#include "cJSON.h"
#include "tinyxml2.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
namespace app {
std::string plain_text(const std::string &html, size_t maximum) {
    std::string out;
    bool tag = false;
    out.reserve(std::min(html.size(), maximum));
    for (size_t i = 0; i < html.size() && out.size() < maximum; ++i) {
        char c = html[i];
        if (c == '<') {
            tag = true;
            continue;
        }
        if (c == '>') {
            tag = false;
            c = ' ';
        }
        if (tag)
            continue;
        if (c == '&') {
            auto end = html.find(';', i + 1);
            if (end != std::string::npos && end - i < 12) {
                auto entity = html.substr(i, end - i + 1);
                const char *replacement = nullptr;
                if (entity == "&amp;")
                    replacement = "&";
                else if (entity == "&lt;")
                    replacement = "<";
                else if (entity == "&gt;")
                    replacement = ">";
                else if (entity == "&quot;")
                    replacement = "\"";
                else if (entity == "&apos;" || entity == "&#39;")
                    replacement = "'";
                else if (entity == "&nbsp;")
                    replacement = " ";
                if (replacement) {
                    out += replacement;
                    i = end;
                    continue;
                }
            }
        }
        if ((c == '\r' || c == '\n' || c == '\t' || c == ' ') && (out.empty() || out.back() == ' '))
            continue;
        out += c == '\r' || c == '\n' || c == '\t' ? ' ' : c;
    }
    // Do not leave a truncated UTF-8 codepoint at the end.
    if (!out.empty()) {
        size_t start = out.size() - 1;
        while (start > 0 && (static_cast<unsigned char>(out[start]) & 0xC0) == 0x80)
            --start;
        const unsigned char lead = out[start];
        const size_t expected = lead < 0x80 ? 1 : lead < 0xE0 ? 2 : lead < 0xF0 ? 3 : 4;
        if (out.size() - start < expected)
            out.resize(start);
    }
    return out;
}
// All text inside an element, including nested markup: some feeds (The Daily Star) wrap the
// headline in <title><a href="...">Headline</a></title>.
static void collect_text(const tinyxml2::XMLNode *node, std::string &out) {
    for (auto *child = node->FirstChild(); child; child = child->NextSibling()) {
        if (child->ToText())
            out += child->Value();
        else if (child->ToElement())
            collect_text(child, out);
    }
}
static std::string child_text(tinyxml2::XMLElement *node, const char *name) {
    auto *e = node->FirstChildElement(name);
    std::string text;
    if (e)
        collect_text(e, text);
    return text;
}
std::vector<Article> parse_feed(const std::string &xml, uint8_t category, std::string &error) {
    std::vector<Article> out;
    tinyxml2::XMLDocument document;
    if (xml.size() > 192 * 1024 || document.Parse(xml.data(), xml.size()) != tinyxml2::XML_SUCCESS) {
        error = "Invalid or oversized XML feed";
        return out;
    }
    auto *root = document.RootElement();
    if (!root) {
        error = "Empty feed";
        return out;
    }
    bool atom = strcmp(root->Name(), "feed") == 0;
    auto *channel = atom ? root : root->FirstChildElement("channel");
    if (!channel) {
        error = "Expected RSS 2.0 or Atom feed";
        return out;
    }
    std::string publisher = plain_text(child_text(channel, "title"), 64);
    for (auto *item = channel->FirstChildElement(atom ? "entry" : "item"); item && out.size() < NEWS_LIMIT;
         item = item->NextSiblingElement(atom ? "entry" : "item")) {
        Article a;
        a.category = category;
        a.title = plain_text(child_text(item, "title"), 190);
        a.publisher = plain_text(child_text(item, "source"), 64);
        if (a.publisher.empty())
            a.publisher = publisher;
        a.summary = plain_text(child_text(item, atom ? "summary" : "description"), 1200);
        if (a.summary.empty())
            a.summary = plain_text(child_text(item, atom ? "content" : "content:encoded"), 1200);
        a.published = plain_text(child_text(item, atom ? "updated" : "pubDate"), 64);
        if (atom) {
            auto *link = item->FirstChildElement("link");
            if (link && link->Attribute("href"))
                a.url = link->Attribute("href");
        } else
            a.url = child_text(item, "link");
        if (a.title.empty())
            continue;
        if (a.url.size() > 512)
            a.url.resize(512);
        auto duplicate = std::find_if(out.begin(), out.end(), [&](const Article &b) {
            return a.title == b.title || (!a.url.empty() && a.url == b.url);
        });
        if (duplicate == out.end())
            out.push_back(std::move(a));
    }
    error = out.empty() ? "Feed has no readable headlines" : "";
    return out;
}
static bool number(const cJSON *object, const char *key, float &out) {
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(object, key);
    if (!cJSON_IsNumber(v) || !std::isfinite(v->valuedouble))
        return false;
    out = v->valuedouble;
    return true;
}
bool parse_weather(const std::string &json, Weather &w, std::string &error) {
    cJSON *root = cJSON_ParseWithLength(json.c_str(), json.size() + 1);
    if (!root) {
        error = "Invalid weather JSON";
        return false;
    }
    auto *current = cJSON_GetObjectItemCaseSensitive(root, "current");
    auto *daily = cJSON_GetObjectItemCaseSensitive(root, "daily");
    float code = 0;
    bool ok = number(current, "temperature_2m", w.temperature) &&
              number(current, "relative_humidity_2m", w.humidity) &&
              number(current, "wind_speed_10m", w.wind) && number(current, "weather_code", code);
    w.code = static_cast<int>(code);
    const char *keys[] = {"temperature_2m_max", "temperature_2m_min", "weather_code"};
    for (int k = 0; k < 3; ++k)
        for (int day = 0; day < 2; ++day) {
            auto *v = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(daily, keys[k]), day);
            if (!cJSON_IsNumber(v) || !std::isfinite(v->valuedouble)) {
                ok = false;
                continue;
            }
            if (k == 0)
                w.high[day] = v->valuedouble;
            else if (k == 1)
                w.low[day] = v->valuedouble;
            else
                w.daily_code[day] = v->valueint;
        }
    cJSON_Delete(root);
    error = ok ? "" : "Weather fields missing or null";
    return ok;
}
const char *weather_description(int code) {
    if (code == 0)
        return "Clear";
    if (code <= 3)
        return "Cloudy";
    if (code <= 48)
        return "Fog";
    if (code <= 57)
        return "Drizzle";
    if (code <= 67)
        return "Rain";
    if (code <= 77)
        return "Snow";
    if (code <= 82)
        return "Rain showers";
    if (code <= 86)
        return "Snow showers";
    if (code <= 99)
        return "Thunderstorm";
    return "Unknown";
}
} // namespace app
