#include "deck_ui.hpp"
#include "bsp/m5stack_tab5.h"
#include "esp_timer.h"
#include "lvgl.h"
#include "pc_link.hpp"
#include "weather_icon.hpp"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>

extern "C" {
LV_FONT_DECLARE(dashboard_clock_font);
}

namespace {

// ------------------------------------------------------------------ Look
constexpr uint32_t BG = 0x090F17, CARD = 0x111A24, EDGE = 0x1E2B3A, RAISED = 0x1B2836, TEXT = 0xE8F0F7,
                   MUTED = 0x8CA0B3, ACCENT = 0x3FD8D4, WARN = 0xF2B84B, DANGER = 0xF27685;
constexpr int GAP = 24;
constexpr int SCREEN_W = 1280, SCREEN_H = 720;
constexpr int VOL_W = 184;
constexpr int LEFT_W = SCREEN_W - 3 * GAP - VOL_W; // 1024
constexpr int TOP_H = 300;
constexpr int CLOCK_W = 620;
constexpr int APPS_Y = GAP + TOP_H + GAP;
constexpr int APPS_H = SCREEN_H - APPS_Y - GAP;

constexpr int VOLUME_STEP = 2;
constexpr int BRIGHTNESS_LEVELS[] = {100, 60, 30};
constexpr int OFFLINE_DIM = 8;

lv_color_t c(uint32_t hex) {
    return lv_color_hex(hex);
}

lv_obj_t *card(lv_obj_t *parent, int x, int y, int w, int h) {
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_bg_color(o, c(CARD), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(o, 24, 0);
    lv_obj_set_style_border_color(o, c(EDGE), 0);
    lv_obj_set_style_border_width(o, 1, 0);
    lv_obj_set_style_pad_all(o, 24, 0);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    return o;
}

lv_obj_t *label(lv_obj_t *parent, const lv_font_t *font, uint32_t color, const char *text = "") {
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, c(color), 0);
    lv_label_set_text(l, text);
    return l;
}

lv_obj_t *plain_box(lv_obj_t *parent, int w, int h) {
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, w, h);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
    return o;
}

lv_obj_t *button(lv_obj_t *parent, int w, int h, const char *text, const lv_font_t *font) {
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_remove_style_all(b);
    lv_obj_set_size(b, w, h);
    lv_obj_set_style_radius(b, 18, 0);
    lv_obj_set_style_bg_color(b, c(RAISED), 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(b, c(EDGE), LV_STATE_PRESSED);
    lv_obj_set_style_transform_scale(b, 240, LV_STATE_PRESSED);
    lv_obj_set_style_transform_pivot_x(b, w / 2, 0);
    lv_obj_set_style_transform_pivot_y(b, h / 2, 0);
    lv_obj_t *l = label(b, font, TEXT, text);
    lv_obj_center(l);
    return b;
}

// ------------------------------------------------------------------ Widgets
struct Tile {
    lv_obj_t *obj, *badge, *initial, *icon, *name, *status;
    int icon_px; // displayed icon edge in pixels
    int64_t status_until;
};

// UI-owned copies of the app icons (survive tile rebuilds; only touched on the LVGL task).
struct IconBuffer {
    uint8_t *pixels;
    lv_image_dsc_t dsc;
};
IconBuffer icon_buffers[pclink::MAX_APPS];

struct Ui {
    lv_obj_t *time, *seconds, *ampm, *date, *status_dot, *status_text, *brightness_btn;
    lv_obj_t *wx_place, *wx_icon, *wx_temp, *wx_text, *wx_detail, *wx_wait;
    lv_obj_t *fc_name[pclink::FORECAST_DAYS], *fc_icon[pclink::FORECAST_DAYS], *fc_temp[pclink::FORECAST_DAYS];
    lv_obj_t *fc_col[pclink::FORECAST_DAYS];
    lv_obj_t *apps_row;
    Tile tiles[pclink::MAX_APPS];
    int tile_count;
    lv_obj_t *vol_pct, *vol_slider, *vol_mute, *vol_mute_label, *vol_plus, *vol_minus, *vol_device;
} ui;

struct UiState {
    uint32_t volume_gen = UINT32_MAX, weather_gen = UINT32_MAX, apps_gen = UINT32_MAX, launch_seq = 0;
    uint32_t icons_gen = UINT32_MAX;
    int64_t last_second = -1;
    bool connected = false, connected_known = false;
    int volume = -1;
    bool muted = false;
    int64_t hold_volume_until = 0; // ignore PC echoes right after a local change
    int64_t last_slider_send = 0;
    int64_t offline_since = 0;
    int brightness_index = 0;
    int applied_brightness = -1;
} st;

void set_hidden(lv_obj_t *o, bool hidden) {
    if (hidden)
        lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
    else
        lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
}

int64_t now_us() {
    return esp_timer_get_time();
}

void apply_brightness(int percent) {
    if (percent != st.applied_brightness) {
        st.applied_brightness = percent;
        bsp_display_brightness_set(percent);
    }
}

// ------------------------------------------------------------------ Volume
void show_volume() {
    if (st.volume < 0)
        lv_label_set_text(ui.vol_pct, "--");
    else
        lv_label_set_text_fmt(ui.vol_pct, "%d", st.volume);
    if (!lv_obj_has_state(ui.vol_slider, LV_STATE_PRESSED))
        lv_slider_set_value(ui.vol_slider, st.volume < 0 ? 0 : st.volume, LV_ANIM_ON);
    lv_label_set_text(ui.vol_mute_label, st.muted ? LV_SYMBOL_MUTE "  Muted" : LV_SYMBOL_VOLUME_MAX "  Mute");
    lv_obj_set_style_bg_color(ui.vol_mute, c(st.muted ? DANGER : RAISED), 0);
    lv_obj_set_style_text_color(ui.vol_mute_label, c(st.muted ? 0x2A0A10 : TEXT), 0);
    const uint32_t bar = st.muted ? MUTED : ACCENT;
    lv_obj_set_style_bg_color(ui.vol_slider, c(bar), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(ui.vol_slider, c(bar), LV_PART_KNOB);
    lv_obj_set_style_text_color(ui.vol_pct, c(st.muted ? MUTED : TEXT), 0);
}

void local_volume(int level, bool send) {
    level = level < 0 ? 0 : (level > 100 ? 100 : level);
    st.volume = level;
    if (level > 0)
        st.muted = false;
    st.hold_volume_until = now_us() + 800000;
    show_volume();
    if (send)
        pclink::set_volume(level);
}

void on_slider(lv_event_t *e) {
    const lv_event_code_t code = lv_event_get_code(e);
    const int value = lv_slider_get_value(ui.vol_slider);
    if (code == LV_EVENT_VALUE_CHANGED) {
        // Stream changes while dragging, throttled so the PC is not flooded.
        const bool due = now_us() - st.last_slider_send > 60000;
        if (due)
            st.last_slider_send = now_us();
        local_volume(value, due);
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        local_volume(value, true);
    }
}

void on_step(lv_event_t *e) {
    const int step = int(intptr_t(lv_event_get_user_data(e)));
    local_volume((st.volume < 0 ? 0 : st.volume) + step, true);
}

void on_mute(lv_event_t *) {
    st.muted = !st.muted;
    st.hold_volume_until = now_us() + 800000;
    show_volume();
    pclink::set_mute(st.muted);
}

void build_volume(lv_obj_t *scr) {
    lv_obj_t *panel = card(scr, SCREEN_W - GAP - VOL_W, GAP, VOL_W, SCREEN_H - 2 * GAP);
    lv_obj_set_style_pad_all(panel, 20, 0);
    lv_obj_set_flex_flow(panel, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(panel, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(panel, 10, 0);
    label(panel, &lv_font_montserrat_18, MUTED, "VOLUME");
    ui.vol_pct = label(panel, &lv_font_montserrat_48, TEXT, "--");
    const int bw = VOL_W - 40;
    ui.vol_plus = button(panel, bw, 64, LV_SYMBOL_PLUS, &lv_font_montserrat_32);
    lv_obj_add_event_cb(ui.vol_plus, on_step, LV_EVENT_CLICKED, (void *)intptr_t(VOLUME_STEP));
    lv_obj_add_event_cb(ui.vol_plus, on_step, LV_EVENT_LONG_PRESSED_REPEAT, (void *)intptr_t(VOLUME_STEP));

    // The knob overhangs the bar ends by half its size; padding keeps it off the buttons.
    lv_obj_t *track = plain_box(panel, bw, 1);
    lv_obj_set_flex_grow(track, 1);
    lv_obj_set_style_pad_ver(track, 36, 0);
    lv_obj_add_flag(track, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    ui.vol_slider = lv_slider_create(track);
    lv_obj_set_size(ui.vol_slider, 56, LV_PCT(100));
    lv_obj_align(ui.vol_slider, LV_ALIGN_TOP_MID, 0, 0);
    lv_slider_set_range(ui.vol_slider, 0, 100);
    lv_obj_set_style_bg_color(ui.vol_slider, c(RAISED), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(ui.vol_slider, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(ui.vol_slider, 18, LV_PART_MAIN);
    lv_obj_set_style_radius(ui.vol_slider, 18, LV_PART_INDICATOR);
    lv_obj_set_style_pad_all(ui.vol_slider, 6, LV_PART_KNOB);
    lv_obj_set_style_border_color(ui.vol_slider, c(TEXT), LV_PART_KNOB);
    lv_obj_set_style_border_width(ui.vol_slider, 4, LV_PART_KNOB);
    // Generous touch area around the narrow bar.
    lv_obj_set_ext_click_area(ui.vol_slider, 40);
    lv_obj_add_event_cb(ui.vol_slider, on_slider, LV_EVENT_VALUE_CHANGED, nullptr);
    lv_obj_add_event_cb(ui.vol_slider, on_slider, LV_EVENT_RELEASED, nullptr);
    lv_obj_add_event_cb(ui.vol_slider, on_slider, LV_EVENT_PRESS_LOST, nullptr);

    ui.vol_minus = button(panel, bw, 64, LV_SYMBOL_MINUS, &lv_font_montserrat_32);
    lv_obj_add_event_cb(ui.vol_minus, on_step, LV_EVENT_CLICKED, (void *)intptr_t(-VOLUME_STEP));
    lv_obj_add_event_cb(ui.vol_minus, on_step, LV_EVENT_LONG_PRESSED_REPEAT, (void *)intptr_t(-VOLUME_STEP));

    ui.vol_mute = button(panel, bw, 64, "", &lv_font_montserrat_18);
    ui.vol_mute_label = lv_obj_get_child(ui.vol_mute, 0);
    lv_obj_add_event_cb(ui.vol_mute, on_mute, LV_EVENT_CLICKED, nullptr);
    show_volume();
}

// ------------------------------------------------------------------ Clock
void on_brightness(lv_event_t *) {
    st.brightness_index = (st.brightness_index + 1) % int(sizeof(BRIGHTNESS_LEVELS) / sizeof(int));
    apply_brightness(BRIGHTNESS_LEVELS[st.brightness_index]);
}

void build_clock(lv_obj_t *scr) {
    lv_obj_t *box = card(scr, GAP, GAP, CLOCK_W, TOP_H);
    lv_obj_t *row = plain_box(box, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_pos(row, 0, 6);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
    lv_obj_set_style_pad_column(row, 10, 0);
    ui.time = label(row, &dashboard_clock_font, TEXT, "--:--");
    ui.seconds = label(row, &lv_font_montserrat_48, MUTED, "");
    lv_obj_set_style_pad_bottom(ui.seconds, 22, 0);
    ui.ampm = label(row, &lv_font_montserrat_32, MUTED, "");
    lv_obj_set_style_pad_bottom(ui.ampm, 26, 0);
    ui.date = label(box, &lv_font_montserrat_32, ACCENT, "Waiting for PC time");
    lv_obj_set_pos(ui.date, 4, 140);

    ui.status_dot = lv_obj_create(box);
    lv_obj_remove_style_all(ui.status_dot);
    lv_obj_set_size(ui.status_dot, 14, 14);
    lv_obj_set_style_radius(ui.status_dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(ui.status_dot, LV_OPA_COVER, 0);
    lv_obj_align(ui.status_dot, LV_ALIGN_BOTTOM_LEFT, 6, -14);
    ui.status_text = label(box, &lv_font_montserrat_18, MUTED, "");
    lv_obj_align(ui.status_text, LV_ALIGN_BOTTOM_LEFT, 30, -10);

    ui.brightness_btn = button(box, 64, 52, LV_SYMBOL_EYE_OPEN, &lv_font_montserrat_24);
    lv_obj_align(ui.brightness_btn, LV_ALIGN_BOTTOM_RIGHT, 0, 0);
    lv_obj_add_event_cb(ui.brightness_btn, on_brightness, LV_EVENT_CLICKED, nullptr);
}

struct WallTime {
    int tm_year, tm_mon, tm_mday, tm_wday, tm_hour, tm_min, tm_sec;
};

// Seconds since 1970 (already in local time) to calendar fields; Howard Hinnant's civil_from_days.
WallTime wall_time(int64_t seconds) {
    int64_t days = seconds / 86400, rem = seconds % 86400;
    if (rem < 0) {
        rem += 86400;
        --days;
    }
    WallTime w{};
    w.tm_hour = int(rem / 3600);
    w.tm_min = int(rem / 60 % 60);
    w.tm_sec = int(rem % 60);
    w.tm_wday = int((days % 7 + 11) % 7); // 1970-01-01 was a Thursday
    const int64_t z = days + 719468, era = (z >= 0 ? z : z - 146096) / 146097;
    const int64_t doe = z - era * 146097, yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
    w.tm_mday = int(doy - (153 * mp + 2) / 5 + 1);
    const int month = int(mp < 10 ? mp + 3 : mp - 9);
    w.tm_mon = month - 1;
    w.tm_year = int(yoe + era * 400 + (month <= 2)) - 1900;
    return w;
}

void update_clock(const pclink::Snapshot &s) {
    if (!s.time_valid) {
        st.last_second = -1;
        return;
    }
    if (s.local_seconds == st.last_second)
        return;
    st.last_second = s.local_seconds;
    static const char *const DAYS[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
    static const char *const MONTHS[] = {"January", "February", "March",     "April",   "May",      "June",
                                         "July",    "August",   "September", "October", "November", "December"};
    const WallTime tm = wall_time(s.local_seconds); // the PC sends local wall time: no zone conversion
    int hour = tm.tm_hour;
    if (s.clock_24h) {
        lv_label_set_text_fmt(ui.time, "%02d:%02d", hour, tm.tm_min);
        lv_label_set_text(ui.ampm, "");
    } else {
        lv_label_set_text(ui.ampm, hour < 12 ? "AM" : "PM");
        hour %= 12;
        lv_label_set_text_fmt(ui.time, "%d:%02d", hour ? hour : 12, tm.tm_min);
    }
    lv_label_set_text_fmt(ui.seconds, "%02d", tm.tm_sec);
    lv_label_set_text_fmt(ui.date, "%s %d %s", DAYS[tm.tm_wday], tm.tm_mday, MONTHS[tm.tm_mon]);
}

// ------------------------------------------------------------------ Weather
void build_weather(lv_obj_t *scr) {
    const int x = GAP + CLOCK_W + GAP;
    const int w = LEFT_W - CLOCK_W - GAP;
    lv_obj_t *box = card(scr, x, GAP, w, TOP_H);
    ui.wx_place = label(box, &lv_font_montserrat_18, MUTED, "WEATHER");
    lv_obj_set_pos(ui.wx_place, 0, 0);
    ui.wx_icon = plain_box(box, 104, 104);
    lv_obj_set_pos(ui.wx_icon, -6, 26);
    ui.wx_temp = label(box, &lv_font_montserrat_48, TEXT, "");
    lv_obj_set_pos(ui.wx_temp, 110, 34);
    ui.wx_text = label(box, &lv_font_montserrat_24, TEXT, "");
    lv_obj_set_pos(ui.wx_text, 112, 92);
    lv_obj_set_width(ui.wx_text, w - 48 - 112);
    lv_label_set_long_mode(ui.wx_text, LV_LABEL_LONG_DOT);
    ui.wx_detail = label(box, &lv_font_montserrat_18, MUTED, "");
    lv_obj_set_pos(ui.wx_detail, 0, 138);
    lv_obj_set_width(ui.wx_detail, w - 48);
    lv_label_set_long_mode(ui.wx_detail, LV_LABEL_LONG_DOT);
    ui.wx_wait = label(box, &lv_font_montserrat_24, MUTED, "Waiting for\nweather from PC");
    lv_obj_center(ui.wx_wait);

    const int col_w = (w - 48) / pclink::FORECAST_DAYS;
    for (int i = 0; i < pclink::FORECAST_DAYS; ++i) {
        lv_obj_t *col = plain_box(box, col_w, 96);
        lv_obj_set_pos(col, i * col_w, 172);
        lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(col, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_row(col, 2, 0);
        ui.fc_col[i] = col;
        ui.fc_name[i] = label(col, &lv_font_montserrat_18, MUTED, "");
        ui.fc_icon[i] = plain_box(col, 44, 44);
        ui.fc_temp[i] = label(col, &lv_font_montserrat_18, TEXT, "");
        lv_obj_add_flag(col, LV_OBJ_FLAG_HIDDEN);
    }
}

void update_weather(const pclink::Weather &w) {
    const bool show = w.valid;
    set_hidden(ui.wx_wait, show);
    if (!show)
        return;
    lv_label_set_text(ui.wx_place, w.place[0] ? w.place : "WEATHER");
    weather_icon_draw(ui.wx_icon, w.code, w.day, 104, c(CARD));
    lv_label_set_text_fmt(ui.wx_temp, "%d\xC2\xB0%c", int(lroundf(w.temp)), w.unit);
    lv_label_set_text(ui.wx_text, weather_text(w.code));
    lv_label_set_text_fmt(ui.wx_detail, "Feels %d\xC2\xB0   H %d\xC2\xB0  L %d\xC2\xB0   %d%%   %d %s",
                          int(lroundf(w.feels)), int(lroundf(w.hi)), int(lroundf(w.lo)), w.humidity,
                          int(lroundf(w.wind)), w.wind_unit);
    for (int i = 0; i < pclink::FORECAST_DAYS; ++i) {
        const bool has = i < w.day_count;
        set_hidden(ui.fc_col[i], !has);
        if (!has)
            continue;
        const auto &d = w.days[i];
        lv_label_set_text(ui.fc_name[i], d.name);
        weather_icon_draw(ui.fc_icon[i], d.code, true, 44, c(CARD));
        lv_label_set_text_fmt(ui.fc_temp[i], "%d\xC2\xB0 / %d\xC2\xB0", int(lroundf(d.hi)), int(lroundf(d.lo)));
    }
}

// ------------------------------------------------------------------ Apps
void set_tile_status(Tile &t, const char *text, uint32_t color, int64_t duration_us) {
    lv_label_set_text(t.status, text);
    lv_obj_set_style_text_color(t.status, c(color), 0);
    t.status_until = duration_us ? now_us() + duration_us : 0;
}

void on_tile(lv_event_t *e) {
    const int i = int(intptr_t(lv_event_get_user_data(e)));
    if (i < 0 || i >= ui.tile_count)
        return;
    if (!st.connected) {
        set_tile_status(ui.tiles[i], "PC not connected", WARN, 2500000);
        return;
    }
    set_tile_status(ui.tiles[i], "Opening...", 0xFFFFFF, 4000000);
    pclink::launch_app(i);
}

uint32_t darker(uint32_t rgb, int pct) {
    const int r = ((rgb >> 16) & 0xFF) * pct / 100, g = ((rgb >> 8) & 0xFF) * pct / 100, b = (rgb & 0xFF) * pct / 100;
    return uint32_t(r << 16 | g << 8 | b);
}

void build_apps(const pclink::Snapshot &s) {
    if (ui.apps_row)
        lv_obj_clean(ui.apps_row);
    ui.tile_count = s.app_count;
    const int n = s.app_count > 0 ? s.app_count : 1;
    const int tile_w = (LEFT_W - GAP * (n - 1)) / n;
    for (int i = 0; i < s.app_count; ++i) {
        const auto &app = s.apps[i];
        Tile &t = ui.tiles[i];
        t.status_until = 0;
        t.obj = lv_button_create(ui.apps_row);
        lv_obj_remove_style_all(t.obj);
        lv_obj_set_size(t.obj, tile_w, APPS_H);
        lv_obj_set_style_radius(t.obj, 28, 0);
        lv_obj_set_style_bg_opa(t.obj, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(t.obj, c(app.color), 0);
        lv_obj_set_style_bg_grad_color(t.obj, c(darker(app.color, 55)), 0);
        lv_obj_set_style_bg_grad_dir(t.obj, LV_GRAD_DIR_VER, 0);
        lv_obj_set_style_border_color(t.obj, c(0xFFFFFF), 0);
        lv_obj_set_style_border_opa(t.obj, LV_OPA_10, 0);
        lv_obj_set_style_border_width(t.obj, 2, 0);
        lv_obj_set_style_bg_color(t.obj, c(darker(app.color, 75)), LV_STATE_PRESSED);
        lv_obj_set_style_transform_scale(t.obj, 236, LV_STATE_PRESSED);
        lv_obj_set_style_transform_pivot_x(t.obj, tile_w / 2, 0);
        lv_obj_set_style_transform_pivot_y(t.obj, APPS_H / 2, 0);
        lv_obj_remove_flag(t.obj, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_event_cb(t.obj, on_tile, LV_EVENT_CLICKED, (void *)intptr_t(i));

        const int badge = tile_w >= 200 ? 132 : 104;
        t.badge = lv_obj_create(t.obj);
        lv_obj_remove_style_all(t.badge);
        lv_obj_set_size(t.badge, badge, badge);
        lv_obj_set_style_radius(t.badge, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(t.badge, c(0xFFFFFF), 0);
        lv_obj_set_style_bg_opa(t.badge, LV_OPA_20, 0);
        lv_obj_remove_flag(t.badge, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_align(t.badge, LV_ALIGN_CENTER, 0, -44);
        char initial[2] = {app.name[0] ? app.name[0] : '?', 0};
        t.initial = label(t.badge, &lv_font_montserrat_48, 0xFFFFFF, initial);
        lv_obj_center(t.initial);
        // Real app icon from the PC; shown by update_icons() once it has arrived.
        t.icon_px = tile_w >= 200 ? 120 : 96;
        t.icon = lv_image_create(t.badge);
        lv_obj_remove_flag(t.icon, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_flag(t.icon, LV_OBJ_FLAG_HIDDEN);

        t.name = label(t.obj, tile_w >= 200 ? &lv_font_montserrat_32 : &lv_font_montserrat_24, 0xFFFFFF, app.name);
        lv_obj_set_width(t.name, tile_w - 24);
        lv_obj_set_style_text_align(t.name, LV_TEXT_ALIGN_CENTER, 0);
        lv_label_set_long_mode(t.name, LV_LABEL_LONG_DOT);
        lv_obj_align(t.name, LV_ALIGN_CENTER, 0, 66);

        t.status = label(t.obj, &lv_font_montserrat_18, 0xFFFFFF, app.available ? "" : "Not found on PC");
        lv_obj_set_width(t.status, tile_w - 24);
        lv_obj_set_style_text_align(t.status, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_align(t.status, LV_ALIGN_BOTTOM_MID, 0, -22);
        if (!app.available)
            lv_obj_set_style_opa(t.obj, LV_OPA_50, 0);
    }
}

// Swap each tile's letter for the app's icon (or back, if the PC has none for it).
void update_icons() {
    for (int i = 0; i < ui.tile_count; ++i) {
        Tile &t = ui.tiles[i];
        IconBuffer &buf = icon_buffers[i];
        if (!buf.pixels)
            buf.pixels = static_cast<uint8_t *>(lv_malloc(pclink::ICON_MAX_BYTES));
        if (buf.dsc.data)
            lv_image_cache_drop(&buf.dsc); // pixels are about to be overwritten
        int w = 0, h = 0;
        const bool has = buf.pixels && pclink::copy_icon(i, buf.pixels, w, h);
        if (has) {
            buf.dsc = {};
            buf.dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
            buf.dsc.header.cf = LV_COLOR_FORMAT_RGB565A8;
            buf.dsc.header.w = uint32_t(w);
            buf.dsc.header.h = uint32_t(h);
            buf.dsc.header.stride = uint32_t(w * 2);
            buf.dsc.data_size = uint32_t(w * h * 3);
            buf.dsc.data = buf.pixels;
            lv_image_set_src(t.icon, &buf.dsc);
            lv_image_set_pivot(t.icon, w / 2, h / 2);
            lv_image_set_scale(t.icon, uint32_t(256 * t.icon_px / (w > h ? w : h)));
            lv_obj_center(t.icon);
            lv_obj_invalidate(t.icon);
        }
        set_hidden(t.icon, !has);
        set_hidden(t.initial, has);
        // The translucent circle frames the letter; an icon brings its own shape.
        lv_obj_set_style_bg_opa(t.badge, has ? LV_OPA_TRANSP : LV_OPA_20, 0);
    }
}

void update_tiles(const pclink::Snapshot &s) {
    const int64_t now = now_us();
    if (s.launch.seq != st.launch_seq) {
        st.launch_seq = s.launch.seq;
        const int i = s.launch.index;
        if (i >= 0 && i < ui.tile_count)
            set_tile_status(ui.tiles[i], s.launch.message[0] ? s.launch.message : (s.launch.ok ? "Opened" : "Failed"),
                            s.launch.ok ? 0xFFFFFF : WARN, 3000000);
    }
    for (int i = 0; i < ui.tile_count; ++i) {
        Tile &t = ui.tiles[i];
        if (t.status_until && now > t.status_until) {
            t.status_until = 0;
            lv_label_set_text(t.status, s.apps[i].available ? "" : "Not found on PC");
            lv_obj_set_style_text_color(t.status, c(0xFFFFFF), 0);
        }
    }
}

// ------------------------------------------------------------------ Connection + refresh
void update_connection(const pclink::Snapshot &s) {
    const int64_t now = now_us();
    if (!st.connected_known || s.connected != st.connected) {
        st.connected_known = true;
        st.connected = s.connected;
        lv_obj_set_style_bg_color(ui.status_dot, c(s.connected ? 0x4ADE80 : WARN), 0);
        lv_label_set_text(ui.status_text, s.connected ? "PC connected" : "Waiting for PC agent on USB");
        if (!s.connected)
            st.offline_since = now;
        for (int i = 0; i < ui.tile_count; ++i)
            lv_obj_set_style_opa(ui.tiles[i].obj, (s.connected && s.apps[i].available) ? LV_OPA_COVER : LV_OPA_50, 0);
        lv_obj_set_style_opa(ui.vol_slider, s.connected ? LV_OPA_COVER : LV_OPA_40, 0);
    }
    // When the PC is gone for a while (asleep / off) and nobody touches the screen, dim the backlight.
    const bool idle_offline = !s.connected && now - st.offline_since > 60 * 1000000LL &&
                              lv_display_get_inactive_time(nullptr) > 30000;
    apply_brightness(idle_offline ? OFFLINE_DIM : BRIGHTNESS_LEVELS[st.brightness_index]);
}

void refresh(lv_timer_t *) {
    const pclink::Snapshot s = pclink::snapshot();
    if (s.apps_gen != st.apps_gen) {
        st.apps_gen = s.apps_gen;
        build_apps(s);
        st.connected_known = false; // re-apply tile opacity
        st.icons_gen = s.icons_gen - 1; // re-apply icons to the new tiles
    }
    if (s.icons_gen != st.icons_gen) {
        st.icons_gen = s.icons_gen;
        update_icons();
    }
    update_connection(s);
    update_clock(s);
    if (s.weather_gen != st.weather_gen) {
        st.weather_gen = s.weather_gen;
        update_weather(s.weather);
    }
    if (s.volume_gen != st.volume_gen && now_us() > st.hold_volume_until &&
        !lv_obj_has_state(ui.vol_slider, LV_STATE_PRESSED)) {
        st.volume_gen = s.volume_gen;
        st.volume = s.volume;
        st.muted = s.muted;
        show_volume();
    }
    update_tiles(s);
}

} // namespace

void deck_ui_create() {
    lv_obj_t *scr = lv_screen_active();
    lv_obj_set_style_bg_color(scr, c(BG), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    build_clock(scr);
    build_weather(scr);
    ui.apps_row = plain_box(scr, LEFT_W, APPS_H);
    lv_obj_set_pos(ui.apps_row, GAP, APPS_Y);
    lv_obj_set_flex_flow(ui.apps_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(ui.apps_row, GAP, 0);
    build_volume(scr);

    apply_brightness(BRIGHTNESS_LEVELS[0]);
    refresh(nullptr);
    lv_timer_create(refresh, 200, nullptr);
}
