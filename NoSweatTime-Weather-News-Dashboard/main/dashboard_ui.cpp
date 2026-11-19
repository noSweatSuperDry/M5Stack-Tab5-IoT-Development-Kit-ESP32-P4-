#include "dashboard_ui.hpp"
#include "app_model.hpp"
#include "esp_system.h"
#include "foundation.hpp"
#include "lvgl.h"
#include <algorithm>
#include <cerrno>
#include <climits>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>
extern "C" {
LV_FONT_DECLARE(dashboard_clock_font);
}
namespace {
using app::Command;
using app::Page;

// ---------------------------------------------------------------- Themes and shared styles
struct Palette {
    const char *name;
    uint32_t bg, card, edge, raised, text, muted, accent, on_accent, warn, danger, series2, series3;
    bool dark;
};
constexpr Palette PALETTES[app::THEME_COUNT] = {
    {"Midnight", 0x090F17, 0x111A24, 0x1E2B3A, 0x1B2836, 0xE8F0F7, 0x8CA0B3, 0x3FD8D4, 0x062A2A, 0xF2B84B,
     0xF27685, 0xF2B84B, 0x9D8CFF, true},
    {"Graphite", 0x121212, 0x1C1C1E, 0x2C2C2E, 0x2A2A2D, 0xF2F2F2, 0xA0A0A5, 0xF2B84B, 0x2A1A00, 0xF2B84B,
     0xF27685, 0x5EC8F2, 0xC69CFF, true},
    {"OLED black", 0x000000, 0x0A0A0A, 0x262626, 0x171717, 0xFFFFFF, 0x9A9A9A, 0x6EE7A8, 0x00301A, 0xF2B84B,
     0xFF6B7A, 0xF2B84B, 0x9D8CFF, true},
    {"Ocean", 0x0B1630, 0x12214A, 0x223566, 0x1B2D5E, 0xEAF0FF, 0x9DB0D8, 0x7FB2FF, 0x0A1A3A, 0xF2C46B,
     0xFF8A95, 0xF2C46B, 0xC6A6FF, true},
    {"Daylight", 0xEEF1F4, 0xFFFFFF, 0xD5DCE3, 0xE4E9EE, 0x14202B, 0x5B6B7A, 0x0E8F8A, 0xFFFFFF, 0xA86400,
     0xC0392B, 0xC77A00, 0x6A4FD8, false},
};
const Palette *pal = &PALETTES[0];
uint8_t active_theme = 0;
enum Role { INHERIT, TEXT, MUTED, ACCENT, WARN, DANGER, ROLE_COUNT };
uint32_t role_color(Role role) {
    switch (role) {
    case MUTED:
        return pal->muted;
    case ACCENT:
        return pal->accent;
    case WARN:
        return pal->warn;
    case DANGER:
        return pal->danger;
    default:
        return pal->text;
    }
}
lv_color_t hex(uint32_t value) {
    return lv_color_hex(value);
}
// Shared styles keep per-object local style allocations low; they are rebuilt on theme changes.
constexpr int FONT_COUNT = 6;
const lv_font_t *font_at(int i) {
    static const lv_font_t *const fonts[FONT_COUNT] = {&lv_font_montserrat_14, &lv_font_montserrat_18,
                                                       &lv_font_montserrat_24, &lv_font_montserrat_32,
                                                       &lv_font_montserrat_48, &dashboard_clock_font};
    return fonts[i];
}
lv_style_t label_styles[FONT_COUNT][ROLE_COUNT];
bool label_ready[FONT_COUNT][ROLE_COUNT]{};
lv_style_t st_card, st_tile, st_button, st_pressed, st_ghost, st_selected, st_row;
bool styles_ready = false;
lv_style_t *label_style(const lv_font_t *font, Role role) {
    int f = 1;
    for (int i = 0; i < FONT_COUNT; ++i)
        if (font_at(i) == font)
            f = i;
    auto &style = label_styles[f][role];
    if (!label_ready[f][role]) {
        lv_style_init(&style);
        lv_style_set_text_font(&style, font);
        if (role != INHERIT)
            lv_style_set_text_color(&style, hex(role_color(role)));
        label_ready[f][role] = true;
    }
    return &style;
}
void init_styles() {
    if (styles_ready)
        return;
    lv_style_init(&st_card);
    lv_style_set_bg_color(&st_card, hex(pal->card));
    lv_style_set_bg_opa(&st_card, LV_OPA_COVER);
    lv_style_set_border_color(&st_card, hex(pal->edge));
    lv_style_set_border_width(&st_card, 1);
    lv_style_set_radius(&st_card, 20);
    lv_style_set_pad_all(&st_card, 0);
    lv_style_set_shadow_width(&st_card, 0);
    lv_style_init(&st_tile);
    lv_style_set_bg_color(&st_tile, hex(pal->card));
    lv_style_set_bg_opa(&st_tile, LV_OPA_COVER);
    lv_style_set_border_color(&st_tile, hex(pal->edge));
    lv_style_set_border_width(&st_tile, 1);
    lv_style_set_radius(&st_tile, 18);
    lv_style_set_pad_all(&st_tile, 0);
    lv_style_init(&st_button);
    lv_style_set_bg_color(&st_button, hex(pal->raised));
    lv_style_set_bg_opa(&st_button, LV_OPA_COVER);
    lv_style_set_text_color(&st_button, hex(pal->text));
    lv_style_set_radius(&st_button, 14);
    lv_style_set_shadow_width(&st_button, 0);
    lv_style_set_border_width(&st_button, 0);
    lv_style_set_pad_all(&st_button, 0);
    lv_style_init(&st_pressed);
    lv_style_set_bg_color(&st_pressed, hex(pal->edge));
    lv_style_set_bg_opa(&st_pressed, LV_OPA_COVER);
    lv_style_init(&st_ghost);
    lv_style_set_bg_opa(&st_ghost, LV_OPA_TRANSP);
    lv_style_init(&st_selected);
    lv_style_set_bg_color(&st_selected, hex(pal->accent));
    lv_style_set_bg_opa(&st_selected, LV_OPA_COVER);
    lv_style_set_text_color(&st_selected, hex(pal->on_accent));
    lv_style_init(&st_row);
    lv_style_set_bg_opa(&st_row, LV_OPA_TRANSP);
    lv_style_set_radius(&st_row, 10);
    lv_style_set_border_side(&st_row, LV_BORDER_SIDE_BOTTOM);
    lv_style_set_border_color(&st_row, hex(pal->edge));
    lv_style_set_border_width(&st_row, 1);
    styles_ready = true;
}
void reset_styles() {
    for (auto *style : {&st_card, &st_tile, &st_button, &st_pressed, &st_ghost, &st_selected, &st_row})
        if (styles_ready)
            lv_style_reset(style);
    styles_ready = false;
    for (int f = 0; f < FONT_COUNT; ++f)
        for (int r = 0; r < ROLE_COUNT; ++r)
            if (label_ready[f][r]) {
                lv_style_reset(&label_styles[f][r]);
                label_ready[f][r] = false;
            }
}

// ---------------------------------------------------------------- UI state
lv_obj_t *body = nullptr, *detail = nullptr, *chart = nullptr, *image = nullptr, *qr_text = nullptr;
lv_obj_t *tiles[4]{};
lv_obj_t *clock_text = nullptr, *ampm_text = nullptr, *date_text = nullptr, *weather_text = nullptr,
         *condition_text = nullptr, *weather_flag = nullptr, *details_text = nullptr, *forecast_value[2]{},
         *forecast_note[2]{};
lv_obj_t *feed_status = nullptr, *news_rows[5]{}, *news_titles[5]{}, *news_meta[5]{}, *news_empty = nullptr,
         *news_dots[9]{}, *chips[6]{};
lv_obj_t *dock_icons[8]{}, *dock = nullptr, *dock_handle = nullptr;
lv_obj_t *settings_status = nullptr, *brightness = nullptr, *brightness_value = nullptr, *check = nullptr,
         *feed_select = nullptr, *motion_switch = nullptr;
lv_obj_t *source_checks[3]{};
lv_obj_t *segments[4][6]{};
int segment_count[4]{};
lv_obj_t *overlay = nullptr, *editor = nullptr, *edit_target = nullptr, *wifi_picker = nullptr;
lv_obj_t *status_time = nullptr, *wifi_icon = nullptr, *wifi_caption = nullptr, *battery_icon = nullptr,
         *battery_text = nullptr;
lv_obj_t *alert_box = nullptr, *alert_text = nullptr, *alert_ok = nullptr;
lv_obj_t *weather_scene = nullptr, *weather_sun = nullptr, *weather_cloud = nullptr, *weather_drops[3]{},
         *weather_flash = nullptr;
lv_chart_series_t *series[3]{};
int wifi_display_state = -1, battery_display = INT_MIN;
uint32_t alert_until = 0, last_low_notice = 0, last_slow = 0, last_anim = 0, last_history = 0;
app::ChargeState last_charge = app::ChargeState::Unknown;
bool last_low = false, first_update = true, rebuild_pending = false;
uint32_t wifi_generation = UINT32_MAX, news_generation = UINT32_MAX, camera_generation = 0, motion_generation = 0;
uint32_t news_resume_at = 0;
size_t news_page = 0;
constexpr uint32_t NEWS_PAGE_INTERVAL_MS = 10000;
constexpr size_t NEWS_PER_PAGE = 5;
lv_image_dsc_t camera_image{};
std::vector<uint16_t> camera_pixels(320 * 240);
bool motion_plot_initialized = false;
app::News visible_news;
app::Article selected_article;
app::Settings draft, config;
app::Weather weather_cache;
int category = 0, settings_group = 0, feed_category = 0;
unsigned touch_mask = 0;
// Power history: one point every ten seconds for the last thirty minutes, kept while on any page.
constexpr int HISTORY = 180;
int16_t volt_history[HISTORY], amp_history[HISTORY];
int history_count = 0, history_head = 0;
struct Field {
    const char *name;
    lv_obj_t *object;
};
std::vector<Field> fields;
const char *categories[] = {"All", "World", "Tech", "Business", "Science", "Climate"};
const char *tool_names[] = {"Motion analyzer",   "Sound monitor",  "Camera and QR",      "Battery and power",
                            "Wi-Fi diagnostics", "microSD logger", "RS-485 diagnostics", "External sensors"};
const char *dock_names[] = {"Motion", "Sound", "Camera", "Power", "Network", "Logger", "RS-485", "Sensors"};
const char *dock_symbols[] = {LV_SYMBOL_SHUFFLE, LV_SYMBOL_AUDIO, LV_SYMBOL_IMAGE, LV_SYMBOL_CHARGE,
                              LV_SYMBOL_WIFI,    LV_SYMBOL_SD_CARD, LV_SYMBOL_USB, LV_SYMBOL_TINT};
const Page tool_pages[] = {Page::Motion,  Page::Audio,  Page::Camera, Page::Power,
                           Page::Network, Page::Logger, Page::RS485,  Page::Sensors};

// ---------------------------------------------------------------- Widget helpers
void set_text(lv_obj_t *object, const char *text) {
    if (object && strcmp(lv_label_get_text(object), text) != 0)
        lv_label_set_text(object, text);
}
void set_text_fmt(lv_obj_t *object, const char *format, ...) {
    char text[768];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    set_text(object, text);
}
void visible(lv_obj_t *object, bool show) {
    if (!object || lv_obj_has_flag(object, LV_OBJ_FLAG_HIDDEN) == !show)
        return;
    if (show)
        lv_obj_remove_flag(object, LV_OBJ_FLAG_HIDDEN);
    else
        lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
}
void show(Page page);
lv_obj_t *label(lv_obj_t *parent, const char *text, int x, int y, int width,
                const lv_font_t *font = &lv_font_montserrat_18, Role role = TEXT) {
    auto *o = lv_label_create(parent);
    lv_obj_add_style(o, label_style(font, role), 0);
    lv_obj_set_pos(o, x, y);
    if (width > 0)
        lv_obj_set_width(o, width);
    lv_label_set_text(o, text);
    return o;
}
lv_obj_t *panel(lv_obj_t *parent, int x, int y, int width, int height, lv_style_t *style = &st_card) {
    auto *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_add_style(o, style, 0);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, width, height);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
    return o;
}
lv_obj_t *shape(lv_obj_t *parent, int x, int y, int w, int h, uint32_t color, int radius) {
    auto *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_bg_color(o, hex(color), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(o, radius, 0);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    return o;
}
enum class Look { Raised, Ghost, Primary };
lv_obj_t *button_base(lv_obj_t *parent, int x, int y, int width, int height, lv_event_cb_t callback,
                      intptr_t data, Look look) {
    auto *o = lv_button_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_add_style(o, &st_button, 0);
    if (look == Look::Ghost)
        lv_obj_add_style(o, &st_ghost, 0);
    if (look == Look::Primary)
        lv_obj_add_style(o, &st_selected, 0);
    lv_obj_add_style(o, &st_pressed, LV_STATE_PRESSED);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, width, height);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    if (callback)
        lv_obj_add_event_cb(o, callback, LV_EVENT_CLICKED, reinterpret_cast<void *>(data));
    return o;
}
lv_obj_t *button(lv_obj_t *parent, const char *text, int x, int y, int width, int height,
                 lv_event_cb_t callback, intptr_t data = 0, Look look = Look::Raised,
                 const lv_font_t *font = &lv_font_montserrat_18) {
    auto *o = button_base(parent, x, y, width, height, callback, data, look);
    auto *t = label(o, text, 0, 0, width - 12, font, INHERIT);
    lv_obj_set_style_text_align(t, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(t);
    return o;
}
// LV_OBJ_FLAG_USER_1 marks a button that currently carries the selected style.
void select_buttons(lv_obj_t *const *buttons, int count, int selected) {
    for (int i = 0; i < count; ++i) {
        if (!buttons[i])
            continue;
        bool has = lv_obj_has_flag(buttons[i], LV_OBJ_FLAG_USER_1);
        if (i == selected && !has) {
            lv_obj_add_style(buttons[i], &st_selected, 0);
            lv_obj_add_flag(buttons[i], LV_OBJ_FLAG_USER_1);
        } else if (i != selected && has) {
            lv_obj_remove_style(buttons[i], &st_selected, 0);
            lv_obj_remove_flag(buttons[i], LV_OBJ_FLAG_USER_1);
        }
    }
}
lv_obj_t *tile(lv_obj_t *parent, const char *caption, int x, int y, int w, int h,
               const lv_font_t *font = &lv_font_montserrat_32, Role role = TEXT) {
    auto *t = panel(parent, x, y, w, h, &st_tile);
    label(t, caption, 24, 16, w - 48, &lv_font_montserrat_18, MUTED);
    auto *value = label(t, "--", 24, 48, w - 48, font, role);
    lv_label_set_long_mode(value, LV_LABEL_LONG_DOT);
    return value;
}
void tile_row(lv_obj_t *parent, const char *const captions[4], int y = 80) {
    for (int i = 0; i < 4; ++i)
        tiles[i] = captions[i] ? tile(parent, captions[i], 24 + i * 312, y, 296, 120) : nullptr;
}
void navigate(lv_event_t *e) {
    show(static_cast<Page>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e))));
}
void action(lv_event_t *e) {
    auto c = static_cast<Command>(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
    const char *text = nullptr;
    if (c == Command::SendRS485 && !fields.empty())
        text = lv_textarea_get_text(fields[0].object);
    if (!app::command(c, text) && detail)
        set_text(detail, "Command queue busy. Retry.");
}
lv_obj_t *command_button(lv_obj_t *p, const char *text, int x, int y, int w, Command c,
                         Look look = Look::Raised) {
    return button(p, text, x, y, w, 56, action, static_cast<intptr_t>(c), look);
}
lv_chart_series_t *chart_series(uint32_t color, lv_chart_axis_t axis = LV_CHART_AXIS_PRIMARY_Y) {
    return lv_chart_add_series(chart, hex(color), axis);
}
lv_obj_t *make_chart(lv_obj_t *parent, int x, int y, int w, int h, uint32_t points, int min, int max) {
    chart = lv_chart_create(parent);
    lv_obj_set_pos(chart, x, y);
    lv_obj_set_size(chart, w, h);
    lv_obj_set_style_bg_opa(chart, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(chart, 0, 0);
    lv_obj_set_style_line_color(chart, hex(pal->edge), 0);
    lv_obj_set_style_line_width(chart, 3, LV_PART_ITEMS);
    // No point markers: cheaper to rasterize and easier to read on a trend line.
    lv_obj_set_style_width(chart, 0, LV_PART_INDICATOR);
    lv_obj_set_style_height(chart, 0, LV_PART_INDICATOR);
    lv_chart_set_type(chart, LV_CHART_TYPE_LINE);
    lv_chart_set_div_line_count(chart, 5, 0);
    lv_chart_set_point_count(chart, points);
    lv_chart_set_range(chart, LV_CHART_AXIS_PRIMARY_Y, min, max);
    return chart;
}

// Text fields and dropdowns follow the active palette instead of LVGL's default grey.
lv_obj_t *input_style(lv_obj_t *o) {
    lv_obj_set_style_bg_color(o, hex(pal->raised), 0);
    lv_obj_set_style_border_color(o, hex(pal->edge), 0);
    lv_obj_set_style_text_color(o, hex(pal->text), 0);
    lv_obj_set_style_radius(o, 14, 0);
    return o;
}
lv_obj_t *dropdown(lv_obj_t *parent, int x, int y, int w, int h) {
    auto *o = input_style(lv_dropdown_create(parent));
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    return o;
}

// ---------------------------------------------------------------- Page frame
void close_overlay() {
    if (overlay) {
        lv_obj_delete(overlay);
        overlay = editor = edit_target = nullptr;
    }
}
void reset(const char *title, Page page) {
    close_overlay();
    detail = chart = image = qr_text = nullptr;
    std::fill(tiles, tiles + 4, nullptr);
    clock_text = ampm_text = date_text = weather_text = condition_text = weather_flag = details_text = nullptr;
    forecast_value[0] = forecast_value[1] = forecast_note[0] = forecast_note[1] = nullptr;
    feed_status = news_empty = nullptr;
    std::fill(news_rows, news_rows + NEWS_PER_PAGE, nullptr);
    std::fill(news_titles, news_titles + NEWS_PER_PAGE, nullptr);
    std::fill(news_meta, news_meta + NEWS_PER_PAGE, nullptr);
    std::fill(news_dots, news_dots + 9, nullptr);
    std::fill(chips, chips + 6, nullptr);
    std::fill(dock_icons, dock_icons + 8, nullptr);
    dock = dock_handle = nullptr;
    settings_status = brightness = brightness_value = check = feed_select = motion_switch = nullptr;
    wifi_picker = nullptr;
    std::fill(source_checks, source_checks + 3, nullptr);
    for (auto &row : segments)
        std::fill(row, row + 6, nullptr);
    std::fill(segment_count, segment_count + 4, 0);
    weather_scene = weather_sun = weather_cloud = weather_flash = nullptr;
    weather_drops[0] = weather_drops[1] = weather_drops[2] = nullptr;
    series[0] = series[1] = series[2] = nullptr;
    fields.clear();
    lv_obj_clean(body);
    app::set_page(page);
    visible(status_time, page != Page::Dashboard);
    if (title) {
        button(body, LV_SYMBOL_LEFT, 16, 4, 64, 56, navigate,
               static_cast<intptr_t>(page == Page::Diagnostics ? Page::Settings
                                     : page == Page::Touch     ? Page::Diagnostics
                                                               : Page::Dashboard),
               Look::Ghost, &lv_font_montserrat_32);
        label(body, title, 92, 14, 600, &lv_font_montserrat_32);
    }
    first_update = true;
}

// ---------------------------------------------------------------- News
// Accepts RFC 822 ("Sat, 14 Nov 2026 12:00:00 GMT") and ISO 8601 ("2026-11-14T12:00:00Z").
time_t published_utc(const std::string &text) {
    static const char months[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
    tm t{};
    int zone = 0;
    char month[4] = "", tz[8] = "";
    const char *p = text.c_str();
    while (*p && !(*p >= '0' && *p <= '9'))
        ++p;
    int y, mo, d, h, mi, s = 0, n = 0;
    if (sscanf(p, "%4d-%2d-%2dT%2d:%2d%n", &y, &mo, &d, &h, &mi, &n) == 5) {
        const char *rest = p + n;
        if (*rest == ':')
            s = atoi(++rest), rest += 2;
        while (*rest == '.' || (*rest >= '0' && *rest <= '9'))
            ++rest;
        if (*rest == '+' || *rest == '-') {
            int zh = 0, zm = 0;
            sscanf(rest + 1, "%2d:%2d", &zh, &zm);
            zone = (*rest == '-' ? -1 : 1) * (zh * 60 + zm);
        }
        t.tm_mon = mo - 1;
    } else if (sscanf(p, "%d %3s %d %d:%d%n", &d, month, &y, &h, &mi, &n) == 5) {
        const char *rest = p + n;
        if (*rest == ':')
            s = atoi(++rest), rest += 2;
        if (sscanf(rest, " %7s", tz) == 1 && (tz[0] == '+' || tz[0] == '-') && strlen(tz) >= 5) {
            int v = atoi(tz + 1);
            zone = (tz[0] == '-' ? -1 : 1) * ((v / 100) * 60 + v % 100);
        }
        const char *found = strstr(months, month);
        if (!found || strlen(month) != 3)
            return -1;
        t.tm_mon = int(found - months) / 3;
    } else
        return -1;
    t.tm_year = y - 1900;
    t.tm_mday = d;
    t.tm_hour = h;
    t.tm_min = mi;
    t.tm_sec = std::clamp(s, 0, 59);
    time_t utc = app::calendar_utc(t);
    return utc < 0 ? -1 : utc - zone * 60;
}
std::string article_meta(const app::Article &a) {
    std::string meta = a.publisher;
    time_t when = published_utc(a.published), now = time(nullptr);
    char age[32] = "";
    if (when > 0 && now >= 1704067200) {
        long minutes = long(now - when) / 60;
        if (minutes < 1)
            snprintf(age, sizeof(age), "just now");
        else if (minutes < 60)
            snprintf(age, sizeof(age), "%ld min ago", minutes);
        else if (minutes < 48 * 60)
            snprintf(age, sizeof(age), "%ld h ago", minutes / 60);
        else
            snprintf(age, sizeof(age), "%ld days ago", minutes / 1440);
    }
    const std::string when_text = age[0] ? std::string(age) : a.published;
    if (!when_text.empty())
        meta += (meta.empty() ? "" : "  " LV_SYMBOL_BULLET "  ") + when_text;
    return meta;
}
size_t news_total() {
    size_t total = 0;
    for (const auto &a : visible_news.articles)
        if (!category || a.category == category)
            ++total;
    return total;
}
void article_open(lv_event_t *e) {
    auto *row = static_cast<lv_obj_t *>(lv_event_get_current_target(e));
    auto i = reinterpret_cast<intptr_t>(lv_obj_get_user_data(row));
    if (i >= 0 && size_t(i) < visible_news.articles.size()) {
        selected_article = visible_news.articles[i];
        show(Page::Reader);
    }
}
bool same_articles(const app::News &left, const app::News &right) {
    if (left.articles.size() != right.articles.size())
        return false;
    for (size_t i = 0; i < left.articles.size(); ++i) {
        const auto &a = left.articles[i];
        const auto &b = right.articles[i];
        if (a.title != b.title || a.summary != b.summary || a.publisher != b.publisher ||
            a.published != b.published || a.url != b.url || a.category != b.category)
            return false;
    }
    return true;
}
// The four rows are created once per dashboard visit and only relabelled when the page changes.
void populate_news() {
    if (!news_rows[0])
        return;
    news_resume_at = lv_tick_get() + NEWS_PAGE_INTERVAL_MS;
    size_t pages = (news_total() + NEWS_PER_PAGE - 1) / NEWS_PER_PAGE;
    if (news_page >= pages)
        news_page = pages ? pages - 1 : 0;
    for (size_t i = 0; i < 9; ++i) {
        visible(news_dots[i], pages > 1 && i < pages);
        if (i < pages) {
            bool on = i == news_page;
            lv_obj_set_width(news_dots[i], on ? 28 : 10);
            lv_obj_set_style_bg_color(news_dots[i], hex(on ? pal->accent : pal->edge), 0);
        }
    }
    size_t matched = 0, shown = 0;
    for (size_t i = 0; i < visible_news.articles.size() && shown < NEWS_PER_PAGE; ++i) {
        auto &a = visible_news.articles[i];
        if (category && a.category != category)
            continue;
        if (matched++ < news_page * NEWS_PER_PAGE)
            continue;
        lv_obj_set_user_data(news_rows[shown], reinterpret_cast<void *>(intptr_t(i)));
        set_text(news_titles[shown], a.title.c_str());
        set_text(news_meta[shown], article_meta(a).c_str());
        visible(news_rows[shown], true);
        ++shown;
    }
    for (size_t i = shown; i < NEWS_PER_PAGE; ++i)
        visible(news_rows[i], false);
    visible(news_empty, shown == 0);
}
void category_changed(lv_event_t *e) {
    category = reinterpret_cast<intptr_t>(lv_event_get_user_data(e));
    select_buttons(chips, 6, category);
    news_page = 0;
    populate_news();
}
void news_navigate(lv_event_t *e) {
    size_t pages = (news_total() + NEWS_PER_PAGE - 1) / NEWS_PER_PAGE;
    if (!pages)
        return;
    if (reinterpret_cast<intptr_t>(lv_event_get_user_data(e)) < 0)
        news_page = (news_page + pages - 1) % pages;
    else
        news_page = (news_page + 1) % pages;
    populate_news();
}

// ---------------------------------------------------------------- Weather scene
void weather_animation_create(lv_obj_t *parent, int x, int y) {
    weather_scene = panel(parent, x, y, 98, 84, &st_ghost);
    weather_sun = shape(weather_scene, 46, 7, 36, 36, 0xFFC55B, LV_RADIUS_CIRCLE);
    weather_cloud = panel(weather_scene, 3, 10, 86, 48, &st_ghost);
    const uint32_t cloud = pal->dark ? 0xA0B7CA : 0x9AA8B6;
    shape(weather_cloud, 5, 18, 32, 28, cloud, LV_RADIUS_CIRCLE);
    shape(weather_cloud, 25, 3, 42, 42, cloud, LV_RADIUS_CIRCLE);
    shape(weather_cloud, 47, 18, 32, 28, cloud, LV_RADIUS_CIRCLE);
    shape(weather_cloud, 17, 28, 52, 18, cloud, 8);
    for (int i = 0; i < 3; ++i)
        weather_drops[i] = shape(weather_scene, 23 + i * 21, 54, 4, 11, pal->accent, 3);
    weather_flash = label(weather_scene, LV_SYMBOL_CHARGE, 48, 41, 40, &lv_font_montserrat_32, WARN);
}
void animate_weather(const app::Weather &w, unsigned phase) {
    if (!weather_scene)
        return;
    visible(weather_scene, w.valid);
    if (!w.valid)
        return;
    const bool snow = (w.code >= 71 && w.code <= 77) || (w.code >= 85 && w.code <= 86);
    const bool rain = (w.code >= 51 && w.code <= 67) || (w.code >= 80 && w.code <= 82) || w.code >= 95;
    visible(weather_sun, w.code <= 3);
    visible(weather_cloud, w.code > 0);
    visible(weather_flash, w.code >= 95);
    lv_obj_set_style_bg_opa(weather_sun, 195 + (phase % 12) * 5, 0);
    lv_obj_set_x(weather_cloud, 2 + int(phase % 16 < 8 ? phase % 8 : 7 - phase % 8));
    if (w.code >= 95)
        lv_obj_set_style_text_opa(weather_flash, phase % 6 < 3 ? 255 : 70, 0);
    for (int i = 0; i < 3; ++i) {
        visible(weather_drops[i], rain || snow);
        if (!(rain || snow))
            continue;
        lv_obj_set_y(weather_drops[i], 53 + (phase * 3 + i * 7) % 18);
        lv_obj_set_size(weather_drops[i], snow ? 5 : 4, snow ? 5 : 11);
    }
}
const char *weather_symbol_text(int code) {
    return code >= 95 ? "Storm"
           : (code >= 71 && code <= 77) || (code >= 85 && code <= 86) ? "Snow"
           : (code >= 51 && code <= 67) || (code >= 80 && code <= 82) ? "Rain"
           : code >= 45 && code <= 48                                   ? "Fog"
           : code >= 3                                                  ? "Cloudy"
           : code >= 1                                                  ? "Partly cloudy"
                                                                        : "Clear";
}

// ---------------------------------------------------------------- Alerts and status bar
void dismiss_alert(lv_event_t *) {
    alert_until = 0;
    visible(alert_box, false);
}
void notify(const char *message, bool urgent) {
    set_text(alert_text, message);
    lv_obj_set_style_bg_color(alert_box, hex(urgent ? pal->danger : pal->accent), 0);
    lv_obj_set_style_text_color(alert_text, hex(urgent ? 0xFFFFFF : pal->on_accent), 0);
    lv_obj_set_style_text_color(alert_ok, hex(urgent ? 0xFFFFFF : pal->on_accent), 0);
    alert_until = lv_tick_get() + (urgent ? 15000 : 8000);
    visible(alert_box, true);
    lv_obj_move_foreground(alert_box);
}
void update_status(const app::State &s) {
    const bool charging = s.charge_state == app::ChargeState::Charging;
    int key = s.battery_level * 4 + (charging ? 1 : 0) + (s.battery_low ? 2 : 0);
    if (battery_icon && key != battery_display) {
        battery_display = key;
        const int level = s.battery_level;
        const char *symbol = level < 0    ? LV_SYMBOL_BATTERY_EMPTY
                             : charging   ? LV_SYMBOL_CHARGE
                             : level > 80 ? LV_SYMBOL_BATTERY_FULL
                             : level > 55 ? LV_SYMBOL_BATTERY_3
                             : level > 30 ? LV_SYMBOL_BATTERY_2
                             : level > 10 ? LV_SYMBOL_BATTERY_1
                                          : LV_SYMBOL_BATTERY_EMPTY;
        set_text(battery_icon, symbol);
        lv_obj_set_style_text_color(battery_icon,
                                    hex(s.battery_low ? pal->danger : level < 0 ? pal->muted : pal->accent), 0);
        if (level >= 0)
            set_text_fmt(battery_text, "%d%%", level);
        else
            set_text(battery_text, "--%");
    }
    if (wifi_icon && wifi_display_state != int(s.connected)) {
        wifi_display_state = int(s.connected);
        lv_obj_set_style_text_color(wifi_icon, hex(s.connected ? pal->accent : pal->muted), 0);
        set_text(wifi_caption, s.connected ? "Online" : "Offline");
    }
    if (status_time)
        set_text(status_time, s.clock);
    if (s.battery_low && (!last_low || lv_tick_elaps(last_low_notice) > 300000)) {
        notify("Low battery. Connect power.", true);
        last_low_notice = lv_tick_get();
    } else if (charging && last_charge != app::ChargeState::Charging)
        notify("Battery is charging", false);
    last_charge = s.charge_state;
    last_low = s.battery_low;
    if (alert_until && static_cast<int32_t>(alert_until - lv_tick_get()) <= 0) {
        alert_until = 0;
        visible(alert_box, false);
    }
}

// ---------------------------------------------------------------- Dashboard
void toggle_dock(lv_event_t *) {
    if (!dock)
        return;
    const bool open = lv_obj_has_flag(dock, LV_OBJ_FLAG_HIDDEN);
    visible(dock, open);
    set_text(lv_obj_get_child(dock_handle, 0), open ? LV_SYMBOL_DOWN "   Tools" : LV_SYMBOL_UP "   Tools");
    news_resume_at = lv_tick_get() + NEWS_PAGE_INTERVAL_MS;
}
void dashboard() {
    reset(nullptr, Page::Dashboard);
    news_generation = UINT32_MAX;
    news_page = 0;
    label(body, "NoSweatSuperDry", 28, 16, 600, &lv_font_montserrat_32);

    auto *time = panel(body, 24, 72, 470, 568);
    auto *row = lv_obj_create(time);
    lv_obj_remove_style_all(row);
    lv_obj_set_pos(row, 24, 4);
    lv_obj_set_size(row, 430, 116);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
    lv_obj_set_style_pad_column(row, 12, 0);
    lv_obj_remove_flag(row, LV_OBJ_FLAG_CLICKABLE);
    clock_text = label(row, "--:--", 0, 0, 0, &dashboard_clock_font);
    ampm_text = label(row, "", 0, 0, 0, &lv_font_montserrat_32, MUTED);
    lv_obj_set_style_pad_bottom(ampm_text, 14, 0);
    date_text = label(time, "Waiting for RTC / NTP", 28, 132, 420, &lv_font_montserrat_24, MUTED);
    shape(time, 24, 184, 422, 1, pal->edge, 0);
    weather_animation_create(time, 18, 210);
    weather_text = label(time, "--", 132, 204, 230, &lv_font_montserrat_48);
    condition_text = label(time, "Weather unavailable", 134, 264, 312, &lv_font_montserrat_18, MUTED);
    lv_label_set_long_mode(condition_text, LV_LABEL_LONG_DOT);
    label(time, "Weather: Open-Meteo", 28, 528, 300, &lv_font_montserrat_14, MUTED);
    details_text = label(time, "", 28, 322, 300, &lv_font_montserrat_18, MUTED);
    weather_flag = label(time, "", 300, 322, 146, &lv_font_montserrat_18, WARN);
    lv_obj_set_style_text_align(weather_flag, LV_TEXT_ALIGN_RIGHT, 0);
    const char *days[] = {"Today", "Tomorrow"};
    for (int i = 0; i < 2; ++i) {
        auto *t = panel(time, 24 + i * 219, 368, 203, 136, &st_tile);
        lv_obj_set_style_bg_color(t, hex(pal->raised), 0);
        label(t, days[i], 20, 16, 170, &lv_font_montserrat_18, MUTED);
        forecast_value[i] = label(t, "--", 20, 46, 170, &lv_font_montserrat_32);
        forecast_note[i] = label(t, "", 20, 98, 170, &lv_font_montserrat_14, MUTED);
        lv_label_set_long_mode(forecast_note[i], LV_LABEL_LONG_DOT);
    }

    auto *news = panel(body, 510, 72, 746, 568);
    const int chip_width[] = {76, 104, 92, 128, 118, 118};
    for (intptr_t i = 0, x = 16; i < 6; x += chip_width[i] + 8, ++i)
        chips[i] = button(news, categories[i], x, 14, chip_width[i], 56, category_changed, i);
    for (auto *chip : chips)
        lv_obj_set_style_radius(chip, 28, 0);
    select_buttons(chips, 6, category);
    for (size_t i = 0; i < NEWS_PER_PAGE; ++i) {
        news_rows[i] = button_base(news, 16, 80 + i * 86, 714, 82, article_open, 0, Look::Ghost);
        lv_obj_add_style(news_rows[i], &st_row, 0);
        if (i == NEWS_PER_PAGE - 1)
            lv_obj_set_style_border_width(news_rows[i], 0, 0);
        news_titles[i] = label(news_rows[i], "", 12, 4, 690, &lv_font_montserrat_24, TEXT);
        lv_obj_set_height(news_titles[i], 54);
        lv_label_set_long_mode(news_titles[i], LV_LABEL_LONG_DOT);
        news_meta[i] = label(news_rows[i], "", 12, 58, 690, &lv_font_montserrat_14, MUTED);
        lv_label_set_long_mode(news_meta[i], LV_LABEL_LONG_DOT);
        visible(news_rows[i], false);
    }
    news_empty = label(news, "No headlines in this category yet.\nConnect Wi-Fi and enable feeds in Settings.",
                       28, 110, 690, &lv_font_montserrat_24, MUTED);
    visible(news_empty, false);
    for (int i = 0; i < 9; ++i) {
        news_dots[i] = shape(news, 0, 0, 10, 10, pal->edge, 5);
        visible(news_dots[i], false);
    }
    auto *dots = lv_obj_create(news);
    lv_obj_remove_style_all(dots);
    lv_obj_set_pos(dots, 28, 530);
    lv_obj_set_size(dots, 200, 12);
    lv_obj_set_flex_flow(dots, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(dots, 8, 0);
    lv_obj_remove_flag(dots, LV_OBJ_FLAG_CLICKABLE);
    for (auto *dot : news_dots)
        lv_obj_set_parent(dot, dots);
    feed_status = label(news, "", 236, 524, 250, &lv_font_montserrat_14, MUTED);
    button(news, LV_SYMBOL_LEFT, 494, 506, 72, 56, news_navigate, -1, Look::Ghost, &lv_font_montserrat_24);
    button(news, LV_SYMBOL_RIGHT, 574, 506, 72, 56, news_navigate, 1, Look::Ghost, &lv_font_montserrat_24);
    button(news, LV_SYMBOL_REFRESH, 654, 506, 72, 56, action, static_cast<intptr_t>(Command::RefreshNews),
           Look::Ghost, &lv_font_montserrat_24);

    // Collapsed tool dock: a handle under the cards slides the tool bar up over them.
    dock_handle = button(body, LV_SYMBOL_UP "   Tools", 520, 652, 240, 56, toggle_dock, 0, Look::Ghost);
    dock = panel(body, 24, 512, 1232, 128);
    lv_obj_set_style_border_color(dock, hex(pal->accent), 0);
    lv_obj_set_style_border_width(dock, 2, 0);
    for (int i = 0; i < 8; ++i) {
        auto *b = button_base(dock, 8 + i * 152, 10, 148, 104, navigate, static_cast<intptr_t>(tool_pages[i]),
                              Look::Ghost);
        dock_icons[i] = label(b, dock_symbols[i], 0, 16, 148, &lv_font_montserrat_32, INHERIT);
        lv_obj_set_style_text_align(dock_icons[i], LV_TEXT_ALIGN_CENTER, 0);
        auto *name = label(b, dock_names[i], 0, 64, 148, &lv_font_montserrat_18, MUTED);
        lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_CENTER, 0);
    }
    visible(dock, false);
}

// ---------------------------------------------------------------- Keyboard editor
void settings_commit();
void close_editor(lv_event_t *e) {
    bool apply = lv_event_get_code(e) == LV_EVENT_READY && edit_target;
    if (apply)
        lv_textarea_set_text(edit_target, lv_textarea_get_text(editor));
    close_overlay();
    // Every settings group except Wi-Fi saves as soon as a value is confirmed.
    if (apply && app::page() == Page::Settings && settings_group != 0)
        settings_commit();
}
void edit_field(lv_event_t *e) {
    if (overlay)
        return;
    edit_target = static_cast<lv_obj_t *>(lv_event_get_target(e));
    overlay = panel(lv_screen_active(), 0, 0, 1280, 720);
    lv_obj_add_flag(overlay, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_radius(overlay, 0, 0);
    lv_obj_set_style_border_width(overlay, 0, 0);
    lv_obj_set_style_bg_color(overlay, hex(pal->bg), 0);
    const char *name = "Edit value";
    for (auto &f : fields)
        if (f.object == edit_target)
            name = f.name;
    label(overlay, name, 24, 18, 900, &lv_font_montserrat_24, ACCENT);
    label(overlay, "Press " LV_SYMBOL_OK " to apply", 930, 22, 326, &lv_font_montserrat_18, MUTED);
    editor = input_style(lv_textarea_create(overlay));
    lv_obj_set_pos(editor, 24, 70);
    lv_obj_set_size(editor, 1232, 100);
    lv_obj_set_style_text_font(editor, &lv_font_montserrat_24, 0);
    lv_textarea_set_one_line(editor, false);
    lv_textarea_set_max_length(editor, lv_textarea_get_max_length(edit_target));
    lv_textarea_set_text(editor, lv_textarea_get_text(edit_target));
    lv_textarea_set_password_mode(editor, lv_textarea_get_password_mode(edit_target));
    auto *keyboard = lv_keyboard_create(overlay);
    lv_obj_set_align(keyboard, LV_ALIGN_TOP_LEFT);
    lv_obj_set_pos(keyboard, 0, 196);
    lv_obj_set_size(keyboard, 1280, 524);
    lv_keyboard_set_textarea(keyboard, editor);
    lv_obj_add_event_cb(keyboard, close_editor, LV_EVENT_READY, nullptr);
    lv_obj_add_event_cb(keyboard, close_editor, LV_EVENT_CANCEL, nullptr);
}
lv_obj_t *field(lv_obj_t *p, const char *name, const char *v, int x, int y, int w = 420,
                bool password = false) {
    label(p, name, x, y, w, &lv_font_montserrat_18, MUTED);
    auto *o = input_style(lv_textarea_create(p));
    lv_obj_set_pos(o, x, y + 28);
    lv_obj_set_size(o, w, 64);
    lv_textarea_set_one_line(o, true);
    lv_textarea_set_max_length(o, 255);
    lv_textarea_set_text(o, v);
    lv_textarea_set_password_mode(o, password);
    lv_obj_add_event_cb(o, edit_field, LV_EVENT_CLICKED, nullptr);
    fields.push_back({name, o});
    return o;
}
const char *value(size_t i) {
    return i < fields.size() ? lv_textarea_get_text(fields[i].object) : "";
}
uint32_t integer_value(size_t index) {
    const char *text = value(index);
    char *end = nullptr;
    errno = 0;
    unsigned long long parsed = strtoull(text, &end, 10);
    return !text[0] || !end || *end || errno || parsed > UINT32_MAX ? UINT32_MAX
                                                                    : static_cast<uint32_t>(parsed);
}
float decimal_value(size_t index) {
    const char *text = value(index);
    char *end = nullptr;
    errno = 0;
    float parsed = strtof(text, &end);
    return !text[0] || !end || *end || errno ? NAN : parsed;
}

// ---------------------------------------------------------------- Settings
enum SettingsGroup { G_WIFI, G_DISPLAY, G_TIME, G_WEATHER, G_NEWS, G_SAMPLING, G_RS485, G_COUNT };
enum Choice { C_THEME, C_WAKE, C_TIMEOUT, C_MOTION_SECONDS, C_SENSITIVITY, C_UNITS };
constexpr uint32_t TIMEOUTS[] = {60, 300, 600, 1800, 3600};
constexpr uint32_t MOTION_SECONDS_PRESETS[] = {30, 60, 300, 600};
struct Zone {
    const char *name, *rule;
};
constexpr Zone ZONES[] = {{"Helsinki", "EET-2EEST,M3.5.0/3,M10.5.0/4"},
                          {"London", "GMT0BST,M3.5.0/1,M10.5.0"},
                          {"Berlin / Paris", "CET-1CEST,M3.5.0,M10.5.0/3"},
                          {"New York", "EST5EDT,M3.2.0,M11.1.0"},
                          {"Chicago", "CST6CDT,M3.2.0,M11.1.0"},
                          {"Denver", "MST7MDT,M3.2.0,M11.1.0"},
                          {"Los Angeles", "PST8PDT,M3.2.0,M11.1.0"},
                          {"Dhaka", "<+06>-6"},
                          {"India", "IST-5:30"},
                          {"Tokyo", "JST-9"},
                          {"Sydney", "AEST-10AEDT,M10.1.0,M4.1.0/3"},
                          {"UTC", "UTC0"}};
void collect_settings() {
    switch (settings_group) {
    case G_WIFI:
        snprintf(draft.ssid, sizeof(draft.ssid), "%s", value(0));
        snprintf(draft.password, sizeof(draft.password), "%s", value(1));
        break;
    case G_TIME:
        snprintf(draft.timezone, sizeof(draft.timezone), "%s", value(0));
        draft.hour24 = false;
        break;
    case G_WEATHER:
        snprintf(draft.location, sizeof(draft.location), "%s", value(0));
        draft.latitude = decimal_value(1);
        draft.longitude = decimal_value(2);
        break;
    case G_NEWS:
        snprintf(draft.feeds[feed_category], sizeof(draft.feeds[0]), "%s", value(0));
        if (lv_obj_has_state(check, LV_STATE_CHECKED))
            draft.category_mask |= 1 << feed_category;
        else
            draft.category_mask &= ~(1 << feed_category);
        for (unsigned i = 0; i < 3; ++i)
            if (source_checks[i]) {
                if (lv_obj_has_state(source_checks[i], LV_STATE_CHECKED))
                    draft.source_mask |= 1 << i;
                else
                    draft.source_mask &= ~(1 << i);
            }
        break;
    case G_SAMPLING:
        draft.news_minutes = 30;
        draft.weather_minutes = integer_value(0);
        draft.sample_ms = integer_value(1);
        draft.log_seconds = integer_value(2);
        break;
    case G_RS485:
        draft.baud = integer_value(0);
        break;
    }
}
void settings_content();
void rebuild_ui(void *);
void show_save_result(bool ok) {
    set_text(settings_status, ok ? LV_SYMBOL_OK "  Saved" : app::snapshot().settings_status);
    if (settings_status)
        lv_obj_set_style_text_color(settings_status, hex(ok ? pal->accent : pal->danger), 0);
}
void settings_commit() {
    collect_settings();
    bool ok = app::save_settings(draft);
    show_save_result(ok);
    if (ok && draft.theme != active_theme && !rebuild_pending) {
        rebuild_pending = true;
        lv_async_call(rebuild_ui, nullptr);
    }
}
void settings_commit_event(lv_event_t *) {
    settings_commit();
}
void wifi_connect(lv_event_t *) {
    collect_settings();
    show_save_result(app::save_settings(draft));
}
void wifi_selected(lv_event_t *) {
    auto s = app::snapshot();
    unsigned selected = lv_dropdown_get_selected(wifi_picker);
    if (selected > 0 && selected <= s.ap_count && !fields.empty())
        lv_textarea_set_text(fields[0].object, s.ap_ssids[selected - 1]);
}
void settings_group_changed(lv_event_t *e) {
    int next = reinterpret_cast<intptr_t>(lv_event_get_user_data(e));
    collect_settings();
    settings_group = next;
    settings_content();
}
void feed_changed(lv_event_t *) {
    int next = lv_dropdown_get_selected(feed_select);
    collect_settings();
    feed_category = next;
    settings_content();
}
void zone_selected(lv_event_t *e) {
    auto *dropdown = static_cast<lv_obj_t *>(lv_event_get_target(e));
    unsigned i = lv_dropdown_get_selected(dropdown);
    if (i > 0 && i <= sizeof(ZONES) / sizeof(ZONES[0]) && !fields.empty()) {
        lv_textarea_set_text(fields[0].object, ZONES[i - 1].rule);
        settings_commit();
    }
}
int wake_mode() {
    return draft.sleep_seconds == 0 ? 0 : draft.sound_wake ? 2 : 1;
}
void settings_choice(lv_event_t *e) {
    auto data = reinterpret_cast<intptr_t>(lv_event_get_user_data(e));
    int kind = data >> 8, index = data & 0xFF;
    switch (kind) {
    case C_THEME:
        draft.theme = index;
        break;
    case C_WAKE:
        draft.sound_wake = index == 2;
        if (index == 0)
            draft.sleep_seconds = 0;
        else if (draft.sound_wake || draft.sleep_seconds == 0)
            draft.sleep_seconds = 600;
        break;
    case C_TIMEOUT:
        draft.sleep_seconds = TIMEOUTS[index];
        break;
    case C_MOTION_SECONDS:
        draft.motion_wake_seconds = MOTION_SECONDS_PRESETS[index];
        break;
    case C_SENSITIVITY:
        draft.motion_sensitivity = index;
        break;
    case C_UNITS:
        draft.imperial = index == 1;
        break;
    }
    settings_commit();
    if (kind == C_WAKE)
        settings_content(); // The timeout row depends on the wake mode.
    else if (kind != C_THEME)
        for (int s = 0; s < 4; ++s)
            if (segments[s][0] && reinterpret_cast<intptr_t>(lv_obj_get_user_data(segments[s][0])) == kind) {
                int selected = kind == C_TIMEOUT          ? -1
                               : kind == C_MOTION_SECONDS ? -1
                               : kind == C_SENSITIVITY    ? draft.motion_sensitivity
                                                        : draft.imperial;
                for (int i = 0; i < segment_count[s]; ++i)
                    if ((kind == C_TIMEOUT && TIMEOUTS[i] == draft.sleep_seconds) ||
                        (kind == C_MOTION_SECONDS && MOTION_SECONDS_PRESETS[i] == draft.motion_wake_seconds))
                        selected = i;
                select_buttons(segments[s], segment_count[s], selected);
            }
}
// A row of equal buttons where one is highlighted; slot indexes the segments table.
void segmented(lv_obj_t *p, int slot, Choice kind, const char *const *names, int count, int selected, int x,
               int y, int width) {
    int w = (width - (count - 1) * 8) / count;
    for (int i = 0; i < count; ++i) {
        segments[slot][i] = button(p, names[i], x + i * (w + 8), y, w, 56, settings_choice, (kind << 8) | i);
        lv_obj_set_user_data(segments[slot][i], reinterpret_cast<void *>(intptr_t(kind)));
    }
    segment_count[slot] = count;
    select_buttons(segments[slot], count, selected);
}
lv_obj_t *checkbox(lv_obj_t *p, const char *text, bool checked, int x, int y, int w) {
    auto *o = lv_checkbox_create(p);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, 56);
    lv_checkbox_set_text(o, text);
    lv_obj_set_style_text_color(o, hex(pal->text), 0);
    if (checked)
        lv_obj_add_state(o, LV_STATE_CHECKED);
    lv_obj_add_event_cb(o, settings_commit_event, LV_EVENT_VALUE_CHANGED, nullptr);
    return o;
}
void settings_content() {
    reset("Settings", Page::Settings);
    settings_status = label(body, "", 330, 24, 390, &lv_font_montserrat_18, ACCENT);
    lv_label_set_long_mode(settings_status, LV_LABEL_LONG_DOT);
    lv_obj_set_height(settings_status, 24);
    struct Nav {
        const char *text;
        intptr_t group;
    };
    const Nav nav[] = {{LV_SYMBOL_WIFI "   Wi-Fi", G_WIFI},
                       {LV_SYMBOL_IMAGE "   Display", G_DISPLAY},
                       {LV_SYMBOL_LOOP "   Time", G_TIME},
                       {LV_SYMBOL_TINT "   Weather", G_WEATHER},
                       {LV_SYMBOL_LIST "   News feeds", G_NEWS},
                       {LV_SYMBOL_REFRESH "   Sampling", G_SAMPLING},
                       {LV_SYMBOL_USB "   RS-485", G_RS485}};
    lv_obj_t *nav_buttons[G_COUNT]{};
    for (int i = 0; i < G_COUNT; ++i) {
        nav_buttons[i] = button(body, nav[i].text, 24, 80 + i * 66, 280, 58, settings_group_changed, nav[i].group,
                                Look::Ghost);
        auto *t = lv_obj_get_child(nav_buttons[i], 0);
        lv_obj_set_style_text_align(t, LV_TEXT_ALIGN_LEFT, 0);
        lv_obj_align(t, LV_ALIGN_LEFT_MID, 20, 0);
    }
    for (int i = 0; i < G_COUNT; ++i)
        if (i == settings_group) {
            lv_obj_remove_style(nav_buttons[i], &st_ghost, 0);
            lv_obj_set_style_text_color(nav_buttons[i], hex(pal->accent), 0);
        }
    auto *diagnostics = button(body, LV_SYMBOL_EYE_OPEN "   Diagnostics", 24, 80 + G_COUNT * 66 + 20, 280, 58,
                               navigate, static_cast<intptr_t>(Page::Diagnostics), Look::Ghost);
    lv_obj_align(lv_obj_get_child(diagnostics, 0), LV_ALIGN_LEFT_MID, 20, 0);
    auto *p = panel(body, 320, 80, 936, 624);
    char number[48];
    switch (settings_group) {
    case G_WIFI:
        label(p, "Nearby networks", 32, 24, 560, &lv_font_montserrat_18, MUTED);
        wifi_picker = dropdown(p, 32, 52, 560, 60);
        lv_dropdown_set_options(wifi_picker, "Scan to find nearby networks");
        lv_obj_add_event_cb(wifi_picker, wifi_selected, LV_EVENT_VALUE_CHANGED, nullptr);
        wifi_generation = UINT32_MAX;
        command_button(p, LV_SYMBOL_REFRESH "  Scan", 612, 54, 292, Command::ScanWifi);
        lv_textarea_set_max_length(field(p, "Network name (SSID)", draft.ssid, 32, 140), 32);
        lv_textarea_set_max_length(field(p, "Password", draft.password, 484, 140, 420, true), 64);
        button(p, "Connect", 32, 268, 300, 56, wifi_connect, 0, Look::Primary);
        label(p, "Choose a network or type a hidden one, enter the password, then connect.\nCredentials stay on "
                 "this device.",
              32, 350, 872, &lv_font_montserrat_18, MUTED);
        break;
    case G_DISPLAY: {
        label(p, "Brightness", 32, 22, 400, &lv_font_montserrat_18, MUTED);
        brightness = lv_slider_create(p);
        lv_obj_set_pos(brightness, 44, 60);
        lv_obj_set_size(brightness, 740, 28);
        lv_slider_set_range(brightness, 10, 100);
        lv_slider_set_value(brightness, foundation::snapshot().brightness, LV_ANIM_OFF);
        brightness_value = label(p, "", 812, 58, 92, &lv_font_montserrat_24);
        set_text_fmt(brightness_value, "%d%%", foundation::snapshot().brightness);
        lv_obj_add_event_cb(
            brightness,
            [](lv_event_t *e) {
                int v = lv_slider_get_value(static_cast<lv_obj_t *>(lv_event_get_target(e)));
                foundation::preview_brightness(v);
                set_text_fmt(brightness_value, "%d%%", v);
            },
            LV_EVENT_VALUE_CHANGED, nullptr);
        lv_obj_add_event_cb(
            brightness,
            [](lv_event_t *e) {
                foundation::save_brightness(lv_slider_get_value(static_cast<lv_obj_t *>(lv_event_get_target(e))));
            },
            LV_EVENT_RELEASED, nullptr);
        label(p, "Color theme", 32, 112, 400, &lv_font_montserrat_18, MUTED);
        for (int i = 0; i < app::THEME_COUNT; ++i) {
            const auto &t = PALETTES[i];
            auto *b = button(p, t.name, 32 + i * 176, 142, 168, 64, settings_choice, (C_THEME << 8) | i);
            lv_obj_set_style_bg_color(b, hex(t.bg), 0);
            lv_obj_set_style_text_color(b, hex(t.text), 0);
            lv_obj_set_style_border_color(b, hex(i == draft.theme ? t.accent : t.edge), 0);
            lv_obj_set_style_border_width(b, i == draft.theme ? 4 : 1, 0);
        }
        label(p, "Screen wake", 32, 226, 400, &lv_font_montserrat_18, MUTED);
        const char *modes[] = {"Always on", "Touch", "Sound + touch"};
        segmented(p, 0, C_WAKE, modes, 3, wake_mode(), 32, 254, 872);
        if (wake_mode() == 1) {
            label(p, "Turn off after", 32, 330, 400, &lv_font_montserrat_18, MUTED);
            const char *times[] = {"1 min", "5 min", "10 min", "30 min", "1 hour"};
            int selected = -1;
            for (int i = 0; i < 5; ++i)
                if (TIMEOUTS[i] == draft.sleep_seconds)
                    selected = i;
            segmented(p, 1, C_TIMEOUT, times, 5, selected, 32, 358, 872);
        } else
            label(p,
                  wake_mode() == 0 ? "The backlight stays on. Touch and motion wake are not needed."
                                   : "Stays on 10 minutes after the last nearby sound or touch.\nThe microphone "
                                     "listens locally and records nothing.",
                  32, 340, 872, &lv_font_montserrat_18, MUTED);
        shape(p, 32, 436, 872, 1, pal->edge, 0);
        label(p, "Motion wake", 32, 452, 600, &lv_font_montserrat_24);
        label(p, "Pick up or nudge the Tab5 to light the screen", 32, 484, 640, &lv_font_montserrat_18, MUTED);
        motion_switch = lv_switch_create(p);
        lv_obj_set_pos(motion_switch, 824, 456);
        lv_obj_set_size(motion_switch, 80, 44);
        if (draft.motion_wake)
            lv_obj_add_state(motion_switch, LV_STATE_CHECKED);
        lv_obj_add_event_cb(
            motion_switch,
            [](lv_event_t *e) {
                draft.motion_wake = lv_obj_has_state(static_cast<lv_obj_t *>(lv_event_get_target(e)), LV_STATE_CHECKED);
                settings_commit();
            },
            LV_EVENT_VALUE_CHANGED, nullptr);
        const char *durations[] = {"30 s", "1 min", "5 min", "10 min"};
        int stay = -1;
        for (int i = 0; i < 4; ++i)
            if (MOTION_SECONDS_PRESETS[i] == draft.motion_wake_seconds)
                stay = i;
        segmented(p, 2, C_MOTION_SECONDS, durations, 4, stay, 32, 532, 480);
        const char *levels[] = {"Low", "Medium", "High"};
        segmented(p, 3, C_SENSITIVITY, levels, 3, draft.motion_sensitivity, 536, 532, 368);
        break;
    }
    case G_TIME: {
        label(p, "Time zone", 32, 24, 560, &lv_font_montserrat_18, MUTED);
        auto *zones = dropdown(p, 32, 52, 560, 60);
        std::string options = "Choose a preset...";
        unsigned chosen = 0;
        for (unsigned i = 0; i < sizeof(ZONES) / sizeof(ZONES[0]); ++i) {
            options += std::string("\n") + ZONES[i].name;
            if (!strcmp(ZONES[i].rule, draft.timezone))
                chosen = i + 1;
        }
        lv_dropdown_set_options(zones, options.c_str());
        lv_dropdown_set_selected(zones, chosen);
        lv_obj_add_event_cb(zones, zone_selected, LV_EVENT_VALUE_CHANGED, nullptr);
        field(p, "POSIX rule (edit for other zones)", draft.timezone, 32, 140, 872);
        label(p, "The clock syncs over NTP after Wi-Fi connects and the RTC keeps time offline.\nClock format: "
                 "12-hour with AM/PM.",
              32, 268, 872, &lv_font_montserrat_18, MUTED);
        break;
    }
    case G_WEATHER: {
        field(p, "Location name", draft.location, 32, 24, 872);
        snprintf(number, sizeof(number), "%.5f", draft.latitude);
        field(p, "Latitude", number, 32, 140);
        snprintf(number, sizeof(number), "%.5f", draft.longitude);
        field(p, "Longitude", number, 484, 140);
        label(p, "Units", 32, 256, 400, &lv_font_montserrat_18, MUTED);
        const char *units[] = {"Celsius, km/h", "Fahrenheit, mph"};
        segmented(p, 0, C_UNITS, units, 2, draft.imperial ? 1 : 0, 32, 284, 560);
        label(p, "Forecast from Open-Meteo for these coordinates. No API key needed.", 32, 372, 872,
              &lv_font_montserrat_18, MUTED);
        break;
    }
    case G_NEWS:
        label(p, "Category", 32, 24, 420, &lv_font_montserrat_18, MUTED);
        feed_select = dropdown(p, 32, 52, 420, 60);
        lv_dropdown_set_options(feed_select, "All / general\nWorld\nTechnology\nBusiness\nScience\nClimate");
        lv_dropdown_set_selected(feed_select, feed_category);
        lv_obj_add_event_cb(feed_select, feed_changed, LV_EVENT_VALUE_CHANGED, nullptr);
        check = checkbox(p, "Fetch this category", draft.category_mask & (1 << feed_category), 484, 54, 420);
        field(p, "RSS 2.0 or Atom feed URL (HTTPS)", draft.feeds[feed_category], 32, 140, 872);
        label(p, "Extra sources in All", 32, 256, 872, &lv_font_montserrat_18, MUTED);
        for (unsigned i = 0; i < 3; ++i)
            source_checks[i] =
                checkbox(p, app::EXTRA_NAMES[i], draft.source_mask & (1 << i), 32 + i * 292, 284, 284);
        label(p, "News refreshes every 30 minutes and on reconnect. Headlines are newest-first, not trending.",
              32, 372, 872, &lv_font_montserrat_18, MUTED);
        break;
    case G_SAMPLING:
        snprintf(number, sizeof(number), "%lu", (unsigned long)draft.weather_minutes);
        field(p, "Weather refresh, minutes (15-1440)", number, 32, 24);
        snprintf(number, sizeof(number), "%lu", (unsigned long)draft.sample_ms);
        field(p, "Motion interval, ms (20-2000)", number, 484, 24);
        snprintf(number, sizeof(number), "%lu", (unsigned long)draft.log_seconds);
        field(p, "CSV log interval, seconds (1-3600)", number, 32, 140);
        break;
    case G_RS485:
        snprintf(number, sizeof(number), "%lu", (unsigned long)draft.baud);
        field(p, "Baud rate (1200-1000000)", number, 32, 24);
        label(p, "8 data bits, no parity, 1 stop bit, automatic half-duplex direction.\nSIT3088: TX G20, RX G21, "
                 "DIR G34.\nUse the labelled A/B/GND terminal. Enable the terminator only at a bus end.",
              32, 140, 872, &lv_font_montserrat_18, MUTED);
        break;
    }
}

// ---------------------------------------------------------------- Other pages
void touch_target(lv_event_t *e) {
    unsigned i = reinterpret_cast<intptr_t>(lv_event_get_user_data(e));
    touch_mask |= 1U << i;
    auto *o = static_cast<lv_obj_t *>(lv_event_get_target(e));
    lv_obj_add_style(o, &st_selected, 0);
    unsigned count = 0;
    for (unsigned mask = touch_mask; mask; mask >>= 1)
        count += mask & 1;
    set_text_fmt(detail, "%u / 9 targets touched%s", count, count == 9 ? ". All targets reached" : "");
}
void reader() {
    reset("News reader", Page::Reader);
    auto *p = panel(body, 24, 80, 1232, 624);
    lv_obj_add_flag(p, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(p, LV_DIR_VER);
    auto *title = label(p, selected_article.title.c_str(), 40, 28, 1150, &lv_font_montserrat_32);
    lv_obj_update_layout(title);
    int y = lv_obj_get_height(title) + 44;
    label(p, article_meta(selected_article).c_str(), 40, y, 1150, &lv_font_montserrat_18, ACCENT);
    y += 48;
    auto *summary = label(p,
                          selected_article.summary.empty() ? "The publisher supplied no readable summary."
                                                           : selected_article.summary.c_str(),
                          40, y, 1150, &lv_font_montserrat_24);
    lv_obj_update_layout(summary);
    y += lv_obj_get_height(summary) + 36;
    label(p, selected_article.url.c_str(), 40, y, 1150, &lv_font_montserrat_18, MUTED);
}
// Oldest sample on the left. Until thirty minutes are recorded the empty part repeats the oldest
// sample (LVGL's "no point" marker overflows with a non-zero axis minimum).
void power_chart_fill() {
    if (!chart || !series[0])
        return;
    visible(chart, history_count > 0);
    if (!history_count)
        return;
    const int empty = HISTORY - history_count;
    const int oldest = (history_head - history_count + HISTORY) % HISTORY;
    for (int i = 0; i < HISTORY; ++i) {
        const int source = i < empty ? oldest : (oldest + i - empty) % HISTORY;
        lv_chart_set_value_by_id(chart, series[0], i, volt_history[source]);
        lv_chart_set_value_by_id(chart, series[1], i, amp_history[source]);
    }
    lv_chart_refresh(chart);
}
void tool_page(Page page) {
    const char *title = "System diagnostics";
    for (int i = 0; i < 8; ++i)
        if (tool_pages[i] == page)
            title = tool_names[i];
    reset(title, page);
    if (page == Page::Camera) {
        auto *frame = panel(body, 24, 80, 640, 480);
        image = lv_image_create(frame);
        camera_image = {};
        camera_image.header.magic = LV_IMAGE_HEADER_MAGIC;
        camera_image.header.cf = LV_COLOR_FORMAT_RGB565;
        camera_image.header.w = 320;
        camera_image.header.h = 240;
        camera_image.header.stride = 640;
        camera_image.data_size = camera_pixels.size() * 2;
        camera_image.data = reinterpret_cast<const uint8_t *>(camera_pixels.data());
        lv_image_set_src(image, &camera_image);
        lv_image_set_pivot(image, 0, 0);
        lv_image_set_scale(image, 512);
        camera_generation = 0;
        auto *side = panel(body, 680, 80, 576, 624);
        detail = label(side, "Camera stopped", 28, 24, 520, &lv_font_montserrat_24);
        label(side, "QR payload", 28, 120, 520, &lv_font_montserrat_18, MUTED);
        qr_text = label(side, "", 28, 148, 520, &lv_font_montserrat_18);
        lv_obj_set_height(qr_text, 220);
        lv_label_set_long_mode(qr_text, LV_LABEL_LONG_DOT);
        command_button(side, LV_SYMBOL_PLAY "  Start camera", 28, 400, 520, Command::CameraStart, Look::Primary);
        command_button(side, LV_SYMBOL_STOP "  Stop camera", 28, 468, 520, Command::CameraStop);
        command_button(side, LV_SYMBOL_SAVE "  Save snapshot to SD", 28, 536, 520, Command::Capture);
        label(body, "320 x 240 preview, shown at 2x", 24, 580, 640, &lv_font_montserrat_14, MUTED);
        return;
    }
    auto *p = panel(body, 24, 216, 1232, 488);
    if (page == Page::Motion) {
        const char *captions[] = {"X, g", "Y, g", "Z, g", "Rotation, deg/s"};
        tile_row(body, captions);
        lv_obj_set_style_text_color(tiles[0], hex(pal->accent), 0);
        lv_obj_set_style_text_color(tiles[1], hex(pal->series2), 0);
        lv_obj_set_style_text_color(tiles[2], hex(pal->series3), 0);
        detail = label(p, "Starting...", 28, 20, 1176, &lv_font_montserrat_18, MUTED);
        make_chart(p, 28, 60, 1176, 360, 100, -4000, 4000);
        series[0] = chart_series(pal->accent);
        series[1] = chart_series(pal->series2);
        series[2] = chart_series(pal->series3);
        lv_obj_add_flag(chart, LV_OBJ_FLAG_HIDDEN);
        motion_plot_initialized = false;
        label(p, "Acceleration trace, +/-4 g", 28, 440, 1176, &lv_font_montserrat_14, MUTED);
    } else if (page == Page::Audio) {
        const char *captions[] = {"Microphone", "RMS level", "Peak level", "Recording"};
        tile_row(body, captions);
        detail = label(p, "Starting...", 28, 20, 1176, &lv_font_montserrat_18, MUTED);
        make_chart(p, 28, 56, 1176, 320, 64, -32768, 32767);
        series[0] = chart_series(pal->accent);
        lv_chart_set_all_value(chart, series[0], 0);
        lv_obj_add_flag(chart, LV_OBJ_FLAG_HIDDEN);
        command_button(p, LV_SYMBOL_PLAY "  Start microphone", 28, 404, 280, Command::AudioStart, Look::Primary);
        command_button(p, LV_SYMBOL_STOP "  Stop", 324, 404, 280, Command::AudioStop);
        command_button(p, LV_SYMBOL_SAVE "  Record 5s to SD", 620, 404, 280, Command::Record);
        command_button(p, LV_SYMBOL_VOLUME_MAX "  Speaker test", 916, 404, 288, Command::Tone);
    } else if (page == Page::Network) {
        const char *captions[] = {"Status", "Signal", "IP address", "Disconnects"};
        tile_row(body, captions);
        label(p, "Nearby access points", 28, 20, 1176, &lv_font_montserrat_18, MUTED);
        detail = label(p, "Loading Wi-Fi state...", 28, 52, 1176, &lv_font_montserrat_18);
        lv_obj_set_height(detail, 320);
        lv_label_set_long_mode(detail, LV_LABEL_LONG_DOT);
        command_button(p, LV_SYMBOL_REFRESH "  Scan networks", 28, 404, 376, Command::ScanWifi);
        command_button(p, LV_SYMBOL_LOOP "  Reconnect", 428, 404, 376, Command::Reconnect);
        command_button(p, LV_SYMBOL_DOWNLOAD "  Refresh news and weather", 828, 404, 376, Command::Refresh);
    } else if (page == Page::Logger) {
        const char *captions[] = {"microSD", "CSV logging", "Rows written", "Interval"};
        tile_row(body, captions);
        detail = label(p, "microSD status...", 28, 24, 1176, &lv_font_montserrat_24);
        label(p, "CSV includes validity flags and UTC timestamps. Snapshots are PPM; recordings are PCM WAV.", 28,
              360, 1176, &lv_font_montserrat_14, MUTED);
        command_button(p, LV_SYMBOL_SD_CARD "  Mount SD card", 28, 404, 580, Command::MountSD);
        command_button(p, LV_SYMBOL_PLAY "  Start / stop CSV logging", 624, 404, 580, Command::ToggleLog,
                       Look::Primary);
    } else if (page == Page::RS485) {
        const char *captions[] = {"Baud rate", "Transmitted", "Received", "Frame"};
        tile_row(body, captions);
        label(p, "Received bytes (hex)", 28, 20, 1176, &lv_font_montserrat_18, MUTED);
        detail = label(p, "", 28, 52, 1176, &lv_font_montserrat_18);
        lv_obj_set_height(detail, 200);
        lv_label_set_long_mode(detail, LV_LABEL_LONG_DOT);
        field(p, "Text to transmit", "", 28, 276, 860);
        command_button(p, LV_SYMBOL_UPLOAD "  Send text", 908, 304, 296, Command::SendRS485, Look::Primary);
        label(p, "Set the baud rate in Settings > RS-485. Wire A/B/GND to the labelled terminal.", 28, 420, 1176,
              &lv_font_montserrat_14, MUTED);
    } else if (page == Page::Sensors) {
        const char *captions[] = {"Temperature", "Humidity", "Light", "Port"};
        tile_row(body, captions);
        set_text(tiles[3], "Grove I2C");
        detail = label(p, "External sensor status...", 28, 24, 1176, &lv_font_montserrat_24);
        label(p, "Supported: SHT30/31 temperature and humidity, BH1750 light. Grove SDA 53, SCL 54.", 28, 360,
              1176, &lv_font_montserrat_14, MUTED);
        command_button(p, LV_SYMBOL_REFRESH "  Scan Grove I2C", 28, 404, 1176, Command::ScanSensors,
                       Look::Primary);
    } else if (page == Page::Power) {
        const char *captions[] = {"Battery (estimated)", "Voltage", "Current", "Power"};
        tile_row(body, captions);
        detail = label(p, "Power status...", 28, 20, 900, &lv_font_montserrat_18, MUTED);
        label(p, LV_SYMBOL_MINUS " Voltage", 940, 20, 130, &lv_font_montserrat_18, ACCENT);
        auto *amps = label(p, LV_SYMBOL_MINUS " Current", 1070, 20, 140, &lv_font_montserrat_18);
        lv_obj_set_style_text_color(amps, hex(pal->series2), 0);
        make_chart(p, 28, 60, 1176, 340, HISTORY, 6000, 8600);
        lv_chart_set_range(chart, LV_CHART_AXIS_SECONDARY_Y, -3000, 3000);
        series[0] = chart_series(pal->accent);
        series[1] = chart_series(pal->series2, LV_CHART_AXIS_SECONDARY_Y);
        power_chart_fill();
        label(p, "Last 30 minutes, one point every 10 s. The percentage follows M5Stack's 2S voltage estimate, "
                 "not a fuel gauge. Low alert at 20%, clears at 25%.",
              28, 416, 1176, &lv_font_montserrat_14, MUTED);
    } else {
        const char *captions[] = {"Internal RAM free", "Internal RAM low", "PSRAM free", "Uptime"};
        tile_row(body, captions);
        detail = label(p, "Sampling health...", 28, 24, 1176, &lv_font_montserrat_24);
        button(p, "Display and touch check", 28, 404, 1176, 56, navigate, static_cast<intptr_t>(Page::Touch));
    }
}
void show(Page page) {
    switch (page) {
    case Page::Dashboard:
        dashboard();
        break;
    case Page::Settings:
        draft = app::settings();
        settings_content();
        break;
    case Page::Touch:
        reset("Display and touch check", page);
        touch_mask = 0;
        detail = label(body, "0 / 9 targets touched", 28, 80, 1200, &lv_font_montserrat_24, ACCENT);
        for (intptr_t i = 0; i < 9; ++i) {
            char name[24];
            snprintf(name, sizeof(name), "Target %u", unsigned(i + 1));
            button(body, name, 24 + (i % 3) * 418, 128 + (i / 3) * 194, 396, 180, touch_target, i);
        }
        break;
    case Page::Reader:
        reader();
        break;
    default:
        tool_page(page);
        break;
    }
}

// ---------------------------------------------------------------- Periodic updates
float temperature(float c, bool imperial) {
    return imperial ? c * 1.8f + 32 : c;
}
// Show each page for ten seconds; do not change it while the user is interacting.
void scroll_news(lv_timer_t *) {
    if (app::page() != Page::Dashboard || !news_rows[0])
        return;
    auto *input = lv_indev_get_next(nullptr);
    if ((input && lv_indev_get_state(input) == LV_INDEV_STATE_PRESSED) ||
        (dock && !lv_obj_has_flag(dock, LV_OBJ_FLAG_HIDDEN))) {
        news_resume_at = lv_tick_get() + NEWS_PAGE_INTERVAL_MS;
        return;
    }
    if (static_cast<int32_t>(news_resume_at - lv_tick_get()) > 0)
        return;
    size_t pages = (news_total() + NEWS_PER_PAGE - 1) / NEWS_PER_PAGE;
    if (pages > 1)
        news_page = (news_page + 1) % pages;
    populate_news();
}
void record_history(const app::State &s) {
    if (!s.power_valid || (history_count && lv_tick_elaps(last_history) < 10000))
        return;
    last_history = lv_tick_get();
    int16_t v = int16_t(std::clamp(int(s.bus_voltage * 1000), -32000, 32000));
    int16_t a = int16_t(std::clamp(int(s.current * 1000), -32000, 32000));
    volt_history[history_head] = v;
    amp_history[history_head] = a;
    history_head = (history_head + 1) % HISTORY;
    history_count = std::min(history_count + 1, HISTORY);
    if (app::page() == Page::Power && chart && series[0]) {
        if (history_count == 1) {
            power_chart_fill();
            return;
        }
        lv_chart_set_next_value(chart, series[0], v);
        lv_chart_set_next_value(chart, series[1], a);
    }
}
void update_dashboard(const app::State &s) {
    const char *space = strchr(s.clock, ' ');
    if (space) {
        char hhmm[16];
        snprintf(hhmm, sizeof(hhmm), "%.*s", int(space - s.clock), s.clock);
        set_text(clock_text, hhmm[0] == '0' ? hhmm + 1 : hhmm);
        set_text(ampm_text, space + 1);
    } else {
        set_text(clock_text, "--:--");
        set_text(ampm_text, "");
    }
    set_text(date_text, s.date);
    const auto &w = weather_cache;
    const bool imperial = config.imperial;
    if (w.valid) {
        set_text_fmt(weather_text, "%.1f" "\xC2\xB0" "%s", temperature(w.temperature, imperial),
                     imperial ? "F" : "C");
        set_text_fmt(condition_text, "%s  " LV_SYMBOL_BULLET "  %s", app::weather_description(w.code),
                     config.location);
        set_text_fmt(details_text, "RH %.0f%%    Wind %.0f %s", w.humidity, w.wind * (imperial ? 0.621371f : 1),
                     imperial ? "mph" : "km/h");
        set_text(weather_flag, w.loading ? LV_SYMBOL_REFRESH " Updating" : w.stale ? LV_SYMBOL_WARNING " Stale" : "");
        for (int i = 0; i < 2; ++i) {
            set_text_fmt(forecast_value[i], "%.0f" "\xC2\xB0" " / %.0f" "\xC2\xB0",
                         temperature(w.high[i], imperial), temperature(w.low[i], imperial));
            set_text(forecast_note[i], weather_symbol_text(w.daily_code[i]));
        }
    } else {
        set_text(weather_text, "--");
        set_text(condition_text, "Weather unavailable");
        set_text(details_text, w.error);
        set_text(weather_flag, "");
    }
    uint32_t generation;
    bool loading, stale;
    {
        app::Guard g;
        generation = app::news().generation;
        loading = app::news().loading;
        stale = app::news().stale;
    }
    if (generation != news_generation) {
        bool first_display = news_generation == UINT32_MAX;
        news_generation = generation;
        auto fresh = app::news_snapshot();
        if (first_display || !same_articles(visible_news, fresh)) {
            visible_news = std::move(fresh);
            news_page = 0;
            populate_news();
        }
    }
    set_text(feed_status, loading ? "Refreshing..." : !s.connected ? "Offline" : stale ? "Some feeds stale" : "");
    // Tools running in the background light their dock icon.
    const bool active[] = {false, s.audio_active, s.camera_active, false, false, s.logging, false, false};
    // The collapsed handle turns accent-colored while any tool runs in the background.
    const bool any_active = s.audio_active || s.camera_active || s.logging;
    if (dock_handle && lv_obj_has_flag(dock_handle, LV_OBJ_FLAG_USER_2) != any_active) {
        lv_obj_set_style_text_color(dock_handle, hex(any_active ? pal->accent : pal->text), 0);
        if (any_active)
            lv_obj_add_flag(dock_handle, LV_OBJ_FLAG_USER_2);
        else
            lv_obj_remove_flag(dock_handle, LV_OBJ_FLAG_USER_2);
    }
    for (int i = 0; i < 8; ++i)
        if (dock_icons[i] && lv_obj_has_flag(dock_icons[i], LV_OBJ_FLAG_USER_1) != active[i]) {
            lv_obj_set_style_text_color(dock_icons[i], hex(active[i] ? pal->accent : pal->text), 0);
            if (active[i])
                lv_obj_add_flag(dock_icons[i], LV_OBJ_FLAG_USER_1);
            else
                lv_obj_remove_flag(dock_icons[i], LV_OBJ_FLAG_USER_1);
        }
}
const char *charge_text(app::ChargeState c) {
    return c == app::ChargeState::Charging      ? "Charging"
           : c == app::ChargeState::Discharging ? "On battery"
           : c == app::ChargeState::Idle        ? "Idle"
                                                : "Unknown";
}
void update_tool(Page page, const app::State &s, const foundation::Snapshot &h, bool slow) {
    if (page == Page::Motion && detail) {
        if (!s.imu_valid) {
            set_text(detail, s.imu_error);
            return;
        }
        if (!motion_plot_initialized) {
            for (int i = 0; i < 3; ++i)
                lv_chart_set_all_value(chart, series[i], std::clamp(int(s.acceleration[i] * 1000), -4000, 4000));
            motion_plot_initialized = true;
            lv_obj_remove_flag(chart, LV_OBJ_FLAG_HIDDEN);
        }
        float magnitude = sqrtf(s.acceleration[0] * s.acceleration[0] + s.acceleration[1] * s.acceleration[1] +
                                s.acceleration[2] * s.acceleration[2]);
        float rotation = sqrtf(s.gyro[0] * s.gyro[0] + s.gyro[1] * s.gyro[1] + s.gyro[2] * s.gyro[2]);
        for (int i = 0; i < 3; ++i)
            set_text_fmt(tiles[i], "%+.3f", s.acceleration[i]);
        set_text_fmt(tiles[3], "%.1f", rotation);
        set_text_fmt(detail, "%s  " LV_SYMBOL_BULLET "  |a| %.3f g  " LV_SYMBOL_BULLET
                             "  gyro X %+.1f  Y %+.1f  Z %+.1f deg/s",
                     fabsf(magnitude - 1) > 0.15f ? "Moving" : "Near rest", magnitude, s.gyro[0], s.gyro[1],
                     s.gyro[2]);
        if (s.motion_samples != motion_generation) {
            for (int i = 0; i < 3; ++i)
                lv_chart_set_next_value(chart, series[i], std::clamp(int(s.acceleration[i] * 1000), -4000, 4000));
            motion_generation = s.motion_samples;
        }
    } else if (page == Page::Audio && detail) {
        set_text(tiles[0], s.audio_active ? "Listening" : "Stopped");
        set_text(tiles[3], s.recording ? "Recording" : "No");
        if (s.audio_valid) {
            lv_obj_remove_flag(chart, LV_OBJ_FLAG_HIDDEN);
            set_text_fmt(tiles[1], "%.2f%%", s.audio_rms * 100);
            set_text_fmt(tiles[2], "%.1f%%", s.audio_peak * 100);
            set_text_fmt(detail, "%s  " LV_SYMBOL_BULLET "  relative digital level, not calibrated dB SPL",
                         s.audio_status);
            for (int i = 0; i < 64; ++i)
                lv_chart_set_value_by_id(chart, series[0], i, s.waveform[i]);
            lv_chart_refresh(chart);
        } else {
            lv_obj_add_flag(chart, LV_OBJ_FLAG_HIDDEN);
            set_text(tiles[1], "--");
            set_text(tiles[2], "--");
            set_text_fmt(detail, "%s  " LV_SYMBOL_BULLET "  no current microphone samples", s.audio_status);
        }
    } else if (page == Page::Camera && detail) {
        set_text_fmt(detail, "%s\n%lu frames", s.camera_status, (unsigned long)s.camera_frames);
        set_text(qr_text, s.qr);
        if (app::camera_copy(camera_pixels.data(), camera_pixels.size(), camera_generation))
            lv_obj_invalidate(image);
    } else if (!slow) {
        return;
    } else if (page == Page::Network && detail) {
        set_text(tiles[0], s.connected ? "Online" : "Offline");
        if (s.connected)
            set_text_fmt(tiles[1], "%d dBm", s.rssi);
        else
            set_text(tiles[1], "--");
        set_text(tiles[2], s.ip);
        set_text_fmt(tiles[3], "%lu", (unsigned long)s.disconnects);
        set_text_fmt(detail, "%s\n\n%s%.600s", s.network, s.scanning ? "Scanning...\n" : "", s.access_points);
    } else if (page == Page::Power && detail) {
        if (s.battery_level >= 0)
            set_text_fmt(tiles[0], "%d%%", s.battery_level);
        else
            set_text(tiles[0], "--");
        if (s.power_valid) {
            set_text_fmt(tiles[1], "%.2f V", s.bus_voltage);
            set_text_fmt(tiles[2], "%+.2f A", s.current);
            set_text_fmt(tiles[3], "%+.2f W", s.watts);
            set_text_fmt(detail, "%s  " LV_SYMBOL_BULLET "  %s", charge_text(s.charge_state), s.power_error);
        } else
            set_text(detail, s.power_error);
    } else if (page == Page::Logger && detail) {
        set_text(tiles[0], s.sd_mounted ? "Mounted" : "Not mounted");
        set_text(tiles[1], s.logging ? "Active" : "Stopped");
        set_text_fmt(tiles[2], "%lu", (unsigned long)s.logged_rows);
        set_text_fmt(tiles[3], "%lu s", (unsigned long)config.log_seconds);
        set_text_fmt(detail, "%s\n\nLog file: /sdcard/dashboard.csv\nLast saved: %s", s.storage, s.last_file);
    } else if (page == Page::RS485 && detail) {
        set_text_fmt(tiles[0], "%lu", (unsigned long)config.baud);
        set_text_fmt(tiles[1], "%lu B", (unsigned long)s.tx_bytes);
        set_text_fmt(tiles[2], "%lu B", (unsigned long)s.rx_bytes);
        set_text(tiles[3], "8N1");
        set_text_fmt(detail, "%.480s", s.rs485);
    } else if (page == Page::Sensors && detail) {
        if (s.external_valid) {
            set_text_fmt(tiles[0], "%.1f" "\xC2\xB0" "C", s.external_temperature);
            set_text_fmt(tiles[1], "%.0f%%", s.external_humidity);
        } else {
            set_text(tiles[0], "--");
            set_text(tiles[1], "--");
        }
        if (s.light_valid)
            set_text_fmt(tiles[2], "%.0f lux", s.lux);
        else
            set_text(tiles[2], "--");
        set_text(detail, s.external);
    } else if (page == Page::Diagnostics && detail) {
        set_text_fmt(tiles[0], "%lu KiB", (unsigned long)(h.free_internal / 1024));
        set_text_fmt(tiles[1], "%lu KiB", (unsigned long)(h.minimum_internal / 1024));
        set_text_fmt(tiles[2], "%.1f MiB", h.free_psram / 1048576.0);
        set_text_fmt(tiles[3], "%lu h %02lu m", (unsigned long)(h.uptime_seconds / 3600),
                     (unsigned long)(h.uptime_seconds / 60 % 60));
        set_text_fmt(detail,
                     "Firmware %s  " LV_SYMBOL_BULLET "  ESP-IDF %s\nNVS: %s  " LV_SYMBOL_BULLET
                     "  backlight: %s\nClock: %s  " LV_SYMBOL_BULLET "  network: %s %s\nBMI270 samples: %lu  "
                     LV_SYMBOL_BULLET "  camera frames: %lu  " LV_SYMBOL_BULLET "  touches: %lu",
                     app::VERSION, esp_get_idf_version(), esp_err_to_name(h.storage_result),
                     esp_err_to_name(h.brightness_result),
                     s.ntp_synced    ? "NTP synchronized"
                     : s.clock_valid ? "RTC"
                                     : "unsynchronized",
                     s.connected ? "connected" : "offline", s.connected ? s.ip : "",
                     (unsigned long)s.motion_samples, (unsigned long)s.camera_frames, (unsigned long)h.touches);
    } else if (page == Page::Settings && settings_status) {
        if (wifi_picker && s.ap_generation != wifi_generation) {
            wifi_generation = s.ap_generation;
            std::string options = "Choose a detected network...";
            unsigned chosen = 0;
            for (unsigned i = 0; i < s.ap_count; ++i) {
                std::string name = s.ap_ssids[i];
                std::replace(name.begin(), name.end(), '\n', ' ');
                std::replace(name.begin(), name.end(), '\r', ' ');
                char suffix[32];
                snprintf(suffix, sizeof(suffix), "   %d dBm", s.ap_rssi[i]);
                options += "\n" + name + suffix;
                if (!fields.empty() && strcmp(s.ap_ssids[i], value(0)) == 0)
                    chosen = i + 1;
            }
            lv_dropdown_set_options(wifi_picker, options.c_str());
            lv_dropdown_set_selected(wifi_picker, chosen);
        }
        const bool ready = !strcmp(s.settings_status, "Settings ready");
        const bool ok = !strncmp(s.settings_status, "Save: ESP_OK", 12);
        const char *message = ok ? LV_SYMBOL_OK "  Saved" : ready ? "" : s.settings_status;
        char text[200];
        if (wifi_picker)
            snprintf(text, sizeof(text), "%s%s%s", message, message[0] ? "   " LV_SYMBOL_BULLET "   " : "",
                     s.scanning ? "Scanning..." : s.network);
        else
            snprintf(text, sizeof(text), "%s", message);
        set_text(settings_status, text);
        lv_obj_set_style_text_color(settings_status, hex(ok || ready ? pal->accent : pal->danger), 0);
    }
}
void update(lv_timer_t *) {
    if (rebuild_pending)
        return;
    auto page = app::page();
    const bool live = page == Page::Motion || page == Page::Audio || page == Page::Camera;
    const bool slow = first_update || lv_tick_elaps(last_slow) >= 1000;
    if (page == Page::Dashboard && lv_tick_elaps(last_anim) >= 400) {
        last_anim = lv_tick_get();
        animate_weather(weather_cache, lv_tick_get() / 200);
    }
    if (!slow && !live) {
        if (alert_until && static_cast<int32_t>(alert_until - lv_tick_get()) <= 0) {
            alert_until = 0;
            visible(alert_box, false);
        }
        return;
    }
    auto s = app::snapshot();
    if (slow) {
        first_update = false;
        last_slow = lv_tick_get();
        config = app::settings();
        if (config.theme != active_theme && page != Page::Settings && !rebuild_pending) {
            rebuild_pending = true;
            lv_async_call(rebuild_ui, nullptr);
            return;
        }
        update_status(s);
        record_history(s);
        if (page == Page::Dashboard) {
            weather_cache = app::weather_snapshot();
            animate_weather(weather_cache, lv_tick_get() / 200);
            update_dashboard(s);
        }
    }
    if (page != Page::Dashboard)
        update_tool(page, s, foundation::snapshot(), slow);
}

// ---------------------------------------------------------------- Construction
void apply_theme(uint8_t theme) {
    active_theme = theme < app::THEME_COUNT ? theme : 0;
    pal = &PALETTES[active_theme];
    reset_styles();
    init_styles();
    auto *display = lv_display_get_default();
    auto *lv_theme = lv_theme_default_init(display, hex(pal->accent), hex(pal->edge), pal->dark,
                                           &lv_font_montserrat_18);
    lv_display_set_theme(display, lv_theme);
}
void build_screen() {
    auto *screen = lv_screen_active();
    lv_obj_set_style_bg_color(screen, hex(pal->bg), 0);
    lv_obj_set_style_text_color(screen, hex(pal->text), 0);
    lv_obj_remove_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    body = lv_obj_create(screen);
    lv_obj_remove_style_all(body);
    lv_obj_set_pos(body, 0, 0);
    lv_obj_set_size(body, 1280, 720);
    lv_obj_remove_flag(body, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(body, LV_OBJ_FLAG_CLICKABLE);
    // Status cluster is created after the body so it stays above page content.
    status_time = label(screen, "", 736, 18, 150, &lv_font_montserrat_24, MUTED);
    lv_obj_set_style_text_align(status_time, LV_TEXT_ALIGN_RIGHT, 0);
    auto *wifi = button_base(screen, 896, 4, 160, 56, navigate, static_cast<intptr_t>(Page::Network), Look::Ghost);
    wifi_icon = label(wifi, LV_SYMBOL_WIFI, 14, 12, 40, &lv_font_montserrat_24, MUTED);
    wifi_caption = label(wifi, "Offline", 54, 15, 100, &lv_font_montserrat_18, INHERIT);
    auto *battery = button_base(screen, 1064, 4, 128, 56, navigate, static_cast<intptr_t>(Page::Power), Look::Ghost);
    battery_icon = label(battery, LV_SYMBOL_BATTERY_EMPTY, 14, 12, 44, &lv_font_montserrat_24, MUTED);
    battery_text = label(battery, "--%", 60, 14, 64, &lv_font_montserrat_18, INHERIT);
    button(screen, LV_SYMBOL_SETTINGS, 1200, 4, 64, 56, navigate, static_cast<intptr_t>(Page::Settings), Look::Ghost,
           &lv_font_montserrat_24);
    wifi_display_state = -1;
    battery_display = INT_MIN;
    alert_box = panel(screen, 340, 72, 600, 80);
    lv_obj_set_style_border_width(alert_box, 0, 0);
    alert_text = label(alert_box, "", 24, 26, 440, &lv_font_montserrat_18);
    alert_ok = button(alert_box, "OK", 512, 12, 76, 56, dismiss_alert, 0, Look::Ghost);
    visible(alert_box, false);
}
// Theme changes rebuild every object so all shared styles pick up the new palette.
void rebuild_ui(void *) {
    rebuild_pending = false;
    const Page page = app::page();
    close_overlay();
    lv_obj_clean(lv_screen_active());
    body = nullptr;
    reset_styles();
    apply_theme(page == Page::Settings ? draft.theme : app::settings().theme);
    build_screen();
    alert_until = 0;
    if (page == Page::Settings)
        settings_content();
    else
        show(page == Page::Reader || page == Page::Touch ? Page::Dashboard : page);
}
} // namespace
void dashboard_ui_create() {
    apply_theme(app::settings().theme);
    build_screen();
    auto *input = lv_indev_get_next(nullptr);
    if (input)
        lv_indev_add_event_cb(input, [](lv_event_t *) { foundation::touch(); }, LV_EVENT_PRESSED, nullptr);
    dashboard();
    lv_timer_create(update, 200, nullptr);
    lv_timer_create(scroll_news, 250, nullptr);
}
