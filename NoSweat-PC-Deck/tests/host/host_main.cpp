// Host test: renders the deck UI with a fake PC link, drives it by touch and saves screenshots.
#include "deck_ui.hpp"
#include "esp_timer.h"
#include "lvgl.h"
#include "pc_link.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

// ---------------------------------------------------------------- fakes
static int64_t fake_now = 1000000;
int64_t esp_timer_get_time() {
    return fake_now;
}
static int brightness = -1;
int bsp_display_brightness_set(int percent) {
    brightness = percent;
    return 0;
}

static pclink::Snapshot link_state;
static std::vector<std::string> sent;
namespace pclink {
Snapshot snapshot() {
    return link_state;
}
void set_volume(int level) {
    sent.push_back("setvol " + std::to_string(level));
}
void set_mute(bool muted) {
    sent.push_back(muted ? "mute on" : "mute off");
}
void launch_app(int index) {
    sent.push_back("launch " + std::to_string(index));
}
} // namespace pclink

// Icons the fake PC "sent": loaded from $DECK_ICON_DIR/icon<N>.bin (RGB565A8, 128x128) when
// present, otherwise a generated ring so the test does not depend on installed apps.
static std::vector<uint8_t> fake_icons[pclink::MAX_APPS];
static void fail(const char *message);
namespace pclink {
bool copy_icon(int index, uint8_t *dst, int &width, int &height) {
    if (index < 0 || index >= MAX_APPS || fake_icons[index].empty())
        return false;
    width = height = ICON_MAX_SIZE;
    memcpy(dst, fake_icons[index].data(), fake_icons[index].size());
    return true;
}
} // namespace pclink

static void give_icon(int index) {
    const int n = pclink::ICON_MAX_SIZE;
    auto &icon = fake_icons[index];
    icon.assign(size_t(n) * n * 3, 0);
    if (const char *dir = getenv("DECK_ICON_DIR")) {
        char path[512];
        snprintf(path, sizeof(path), "%s/icon%d.bin", dir, index);
        if (FILE *f = fopen(path, "rb")) {
            const size_t got = fread(icon.data(), 1, icon.size(), f);
            fclose(f);
            if (got == icon.size()) {
                ++link_state.icons_gen;
                return;
            }
        }
    }
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x) {
            const int dx = x - n / 2, dy = y - n / 2, r2 = dx * dx + dy * dy;
            const uint16_t color = uint16_t(((x * 31 / n) << 11) | ((y * 63 / n) << 5) | 31);
            icon[2 * (y * n + x)] = uint8_t(color);
            icon[2 * (y * n + x) + 1] = uint8_t(color >> 8);
            icon[size_t(n) * n * 2 + y * n + x] = (r2 < 60 * 60 && r2 > 30 * 30) ? 255 : 0;
        }
    ++link_state.icons_gen;
}

static void drop_icon(int index) {
    fake_icons[index].clear();
    ++link_state.icons_gen;
}

static bool tile_shows_icon(const char *name) {
    lv_obj_t *label = nullptr;
    std::vector<lv_obj_t *> stack{lv_screen_active()};
    while (!stack.empty()) {
        auto *o = stack.back();
        stack.pop_back();
        if (lv_obj_check_type(o, &lv_label_class) && strcmp(lv_label_get_text(o), name) == 0)
            label = o;
        for (unsigned i = 0; i < lv_obj_get_child_count(o); ++i)
            stack.push_back(lv_obj_get_child(o, i));
    }
    if (!label)
        fail(name);
    lv_obj_t *tile = lv_obj_get_parent(label);
    for (unsigned i = 0; i < lv_obj_get_child_count(tile); ++i) {
        lv_obj_t *badge = lv_obj_get_child(tile, i);
        for (unsigned j = 0; j < lv_obj_get_child_count(badge); ++j) {
            lv_obj_t *o = lv_obj_get_child(badge, j);
            if (lv_obj_check_type(o, &lv_image_class))
                return !lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN);
        }
    }
    fail("tile has no icon widget");
    return false;
}

// ---------------------------------------------------------------- harness
static lv_indev_t *pointer;
static lv_point_t position;
static bool pressed;
static std::vector<uint16_t> pixels(1280 * 720);

static void fail(const char *message) {
    fprintf(stderr, "FAIL: %s\n", message);
    exit(1);
}

static void step(int ms = 250) {
    fake_now += int64_t(ms) * 1000;
    lv_tick_inc(ms);
    lv_timer_handler();
    lv_obj_update_layout(lv_screen_active());
    lv_refr_now(nullptr);
}

static lv_obj_t *find(lv_obj_t *o, const char *text) {
    if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN))
        return nullptr;
    if (lv_obj_check_type(o, &lv_label_class) && strstr(lv_label_get_text(o), text))
        return o;
    for (unsigned i = 0; i < lv_obj_get_child_count(o); ++i)
        if (auto *hit = find(lv_obj_get_child(o, i), text))
            return hit;
    return nullptr;
}

static lv_obj_t *find(const char *text) {
    return find(lv_screen_active(), text);
}

static void expect_text(const char *text) {
    if (!find(text)) {
        fprintf(stderr, "missing text: %s\n", text);
        fail("expected text");
    }
}

static void touch(lv_obj_t *o) {
    lv_area_t r;
    lv_obj_get_coords(o, &r);
    position = {(r.x1 + r.x2) / 2, (r.y1 + r.y2) / 2};
    pressed = true;
    lv_indev_read(pointer);
    pressed = false;
    lv_indev_read(pointer);
    step(50);
}

// Touch the clickable ancestor of the label showing `text`.
static void tap(const char *text) {
    lv_obj_t *o = find(text);
    if (!o)
        fail(text);
    while (o && !lv_obj_has_flag(o, LV_OBJ_FLAG_CLICKABLE))
        o = lv_obj_get_parent(o);
    if (!o)
        fail("no clickable parent");
    touch(o);
}

static void bounds(lv_obj_t *o) {
    if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN))
        return;
    lv_area_t r;
    lv_obj_get_coords(o, &r);
    if (r.x1 < 0 || r.y1 < 0 || r.x2 >= 1280 || r.y2 >= 720) {
        fprintf(stderr, "Bounds %d,%d..%d,%d\n", r.x1, r.y1, r.x2, r.y2);
        fail("display bounds");
    }
    if (lv_obj_check_type(o, &lv_button_class) && (lv_obj_get_width(o) < 56 || lv_obj_get_height(o) < 52))
        fail("touch target too small");
    for (unsigned i = 0; i < lv_obj_get_child_count(o); ++i)
        bounds(lv_obj_get_child(o, i));
}

static void capture(const char *name) {
    step();
    bounds(lv_screen_active());
    FILE *f = fopen(name, "wb");
    if (!f)
        fail("screenshot open");
    fprintf(f, "P6\n1280 720\n255\n");
    for (auto p : pixels) {
        unsigned char rgb[] = {static_cast<unsigned char>(((p >> 11) & 31) * 255 / 31),
                               static_cast<unsigned char>(((p >> 5) & 63) * 255 / 63),
                               static_cast<unsigned char>((p & 31) * 255 / 31)};
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

static void expect_sent(const char *what) {
    for (auto &s : sent)
        if (s == what) {
            sent.clear();
            return;
        }
    fprintf(stderr, "expected '%s'; sent:", what);
    for (auto &s : sent)
        fprintf(stderr, " [%s]", s.c_str());
    fprintf(stderr, "\n");
    fail("message to PC");
}

static void set_apps(std::initializer_list<const char *> names) {
    const uint32_t colors[] = {0x5865F2, 0x1A73E8, 0x2A475E, 0xF0465A, 0x1DB954, 0x9146FF};
    link_state.app_count = 0;
    for (auto *n : names) {
        auto &a = link_state.apps[link_state.app_count];
        snprintf(a.name, sizeof(a.name), "%s", n);
        a.color = colors[link_state.app_count];
        a.available = true;
        ++link_state.app_count;
    }
    ++link_state.apps_gen;
}

static void set_weather(int code, bool day, float temp) {
    auto &w = link_state.weather;
    w = {};
    w.valid = true;
    snprintf(w.place, sizeof(w.place), "Helsinki");
    w.unit = 'C';
    snprintf(w.wind_unit, sizeof(w.wind_unit), "km/h");
    w.temp = temp;
    w.feels = temp - 4.7f;
    w.hi = temp + 2;
    w.lo = temp - 0.7f;
    w.humidity = 90;
    w.wind = 22.3f;
    w.code = code;
    w.day = day;
    const char *names[] = {"Fri", "Sat", "Sun"};
    const int codes[] = {61, 3, 73};
    for (int i = 0; i < 3; ++i) {
        snprintf(w.days[i].name, sizeof(w.days[i].name), "%s", names[i]);
        w.days[i].code = codes[i];
        w.days[i].hi = 6.9f - i * 2.5f;
        w.days[i].lo = 5.6f - i * 3.2f;
    }
    w.day_count = 3;
    ++link_state.weather_gen;
}

int main() {
    lv_init();
    auto *display = lv_display_create(1280, 720);
    lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(display, pixels.data(), nullptr, pixels.size() * 2, LV_DISPLAY_RENDER_MODE_DIRECT);
    lv_display_set_flush_cb(display, [](lv_display_t *d, const lv_area_t *, uint8_t *) { lv_display_flush_ready(d); });
    pointer = lv_indev_create();
    lv_indev_set_type(pointer, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(pointer, [](lv_indev_t *, lv_indev_data_t *data) {
        data->point = position;
        data->state = pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
    });

    // 1. Boot: no PC yet. Default tiles, no time, no weather.
    link_state.volume = -1;
    set_apps({"Discord", "Chrome", "Steam", "EA app"});
    deck_ui_create();
    step();
    expect_text("Waiting for PC agent");
    expect_text("Waiting for PC time");
    expect_text("Waiting for");
    expect_text("Discord");
    if (brightness != 100)
        fail("initial brightness");
    tap("Steam");
    expect_text("PC not connected");
    if (!sent.empty())
        fail("launch sent while offline");
    capture("waiting.ppm");

    // 2. PC connected: time Thursday 19 Nov 2026 15:42:07, 24 h, weather, volume 16 %.
    link_state.connected = true;
    link_state.time_valid = true;
    link_state.local_seconds = 1795102927; // 2026-11-19 15:42:07 (local wall time)
    link_state.clock_24h = true;
    link_state.volume = 16;
    link_state.muted = false;
    ++link_state.volume_gen;
    set_weather(55, true, 5.0f);
    step(3000); // let the "PC not connected" note expire
    expect_text("PC connected");
    expect_text("15:42");
    expect_text("Thursday 19 November");
    expect_text("Drizzle");
    expect_text("Fri");
    expect_text("16");
    if (tile_shows_icon("Discord"))
        fail("icon shown before it arrived");
    for (int i = 0; i < 4; ++i)
        give_icon(i);
    step();
    if (!tile_shows_icon("Discord") || !tile_shows_icon("EA app"))
        fail("icons not shown");
    capture("connected.ppm");

    // 3. Tap Steam: launch request, then the PC's reply.
    tap("Steam");
    expect_sent("launch 2");
    expect_text("Opening...");
    link_state.launch = {1, 2, true, "Opened"};
    step();
    expect_text("Opened");
    capture("launch.ppm");

    // 4. Volume: + and - step by 2, mute toggles, PC echo does not fight the local change.
    tap(LV_SYMBOL_PLUS);
    expect_sent("setvol 18");
    expect_text("18");
    link_state.volume = 16; // stale echo from the PC poll
    ++link_state.volume_gen;
    step(100);
    expect_text("18");
    tap(LV_SYMBOL_MINUS);
    tap(LV_SYMBOL_MINUS);
    expect_sent("setvol 14");
    tap("Mute");
    expect_sent("mute on");
    expect_text("Muted");
    capture("muted.ppm");
    // PC reports a change made on the PC (keyboard volume keys) after the hold time.
    step(1000);
    link_state.volume = 42;
    link_state.muted = false;
    ++link_state.volume_gen;
    step();
    expect_text("42");
    expect_text(LV_SYMBOL_VOLUME_MAX "  Mute");

    // 5. Slider drag sends the new level.
    {
        lv_obj_t *slider = nullptr;
        std::vector<lv_obj_t *> stack{lv_screen_active()};
        while (!stack.empty() && !slider) {
            auto *o = stack.back();
            stack.pop_back();
            if (lv_obj_check_type(o, &lv_slider_class))
                slider = o;
            for (unsigned i = 0; i < lv_obj_get_child_count(o); ++i)
                stack.push_back(lv_obj_get_child(o, i));
        }
        if (!slider)
            fail("slider");
        lv_area_t r;
        lv_obj_get_coords(slider, &r);
        if (lv_area_get_height(&r) < 200)
            fail("slider too short");
        const int x = (r.x1 + r.x2) / 2;
        position = {int32_t(x), int32_t(r.y2 - lv_area_get_height(&r) / 2)};
        pressed = true;
        lv_indev_read(pointer);
        step(50);
        position.y = int32_t(r.y1 + lv_area_get_height(&r) / 4); // ~75 %
        lv_indev_read(pointer);
        step(50);
        pressed = false;
        lv_indev_read(pointer);
        step(50);
        const int value = lv_slider_get_value(slider);
        if (value < 65 || value > 85)
            fail("slider value after drag");
        char expect[32];
        snprintf(expect, sizeof(expect), "setvol %d", value);
        expect_sent(expect);
    }

    // 6. 12-hour clock, night thunderstorm, six apps.
    link_state.clock_24h = false;
    link_state.local_seconds += 6 * 3600; // 21:42
    set_weather(95, false, 12.4f);
    set_apps({"Discord", "Chrome", "Steam", "EA app", "Spotify", "Twitch"});
    link_state.apps[5].available = false;
    give_icon(4);
    drop_icon(5); // "not found" apps have no icon: the tile keeps its letter
    step(1000);
    if (!tile_shows_icon("Steam") || !tile_shows_icon("Spotify") || tile_shows_icon("Twitch"))
        fail("icons after tile rebuild");
    expect_text("9:42");
    expect_text("PM");
    expect_text("Thunderstorm");
    expect_text("Twitch");
    expect_text("Not found on PC");
    capture("six-apps.ppm");

    // 7. Clear night and snow icons render.
    set_weather(0, false, -3.0f);
    step();
    expect_text("Clear");
    capture("clear-night.ppm");
    set_weather(73, true, -1.0f);
    step();
    expect_text("Snow");

    // 8. PC goes away: amber status; after a minute without touch the backlight dims.
    link_state.connected = false;
    step();
    expect_text("Waiting for PC agent");
    for (int i = 0; i < 70; ++i)
        step(1000);
    if (brightness != 8)
        fail("offline dim");
    link_state.connected = true;
    step();
    if (brightness != 100)
        fail("brightness restored on reconnect");

    // 9. Brightness button cycles levels.
    tap(LV_SYMBOL_EYE_OPEN);
    if (brightness != 60)
        fail("brightness cycle");

    printf("PASS: deck UI host test\n");
    return 0;
}
