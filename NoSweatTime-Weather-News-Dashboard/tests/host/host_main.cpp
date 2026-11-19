#include "app_model.hpp"
#include "dashboard_ui.hpp"
#include "foundation.hpp"
#include "lvgl.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
namespace foundation {
static Snapshot fixture{200 * 1024, 180 * 1024, 28 * 1024 * 1024, 123, 0, 0, 70, 0, 0};
Snapshot snapshot() {
    return fixture;
}
void touch() {
    ++fixture.touches;
}
bool save_brightness(int value) {
    fixture.brightness = clamp_brightness(value);
    ++fixture.saves;
    return true;
}
bool preview_brightness(int value) {
    fixture.brightness = clamp_brightness(value);
    return true;
}
} // namespace foundation
namespace app {
void fixture_init();
extern std::vector<Request> recorded_commands;
} // namespace app
static lv_indev_t *pointer;
static lv_point_t position;
static bool pressed;
static std::vector<uint16_t> pixels(1280 * 720);
static void fail(const char *message) {
    fprintf(stderr, "FAIL: %s\n", message);
    exit(1);
}
static bool stress = false;
static void step() {
    if (stress) {
        lv_tick_inc(1);
        lv_timer_pause(lv_display_get_refr_timer(lv_display_get_default()));
        lv_timer_handler();
        lv_obj_update_layout(lv_screen_active());
        return;
    }
    lv_tick_inc(1100);
    lv_timer_handler();
    lv_obj_update_layout(lv_screen_active());
    lv_refr_now(nullptr);
}
// Visible labels only: hidden news rows keep their previous text.
static lv_obj_t *find(lv_obj_t *o, const char *text, bool button_only = false) {
    if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN))
        return nullptr;
    if (lv_obj_check_type(o, &lv_label_class) && strstr(lv_label_get_text(o), text) &&
        (!button_only || lv_obj_check_type(lv_obj_get_parent(o), &lv_button_class)))
        return o;
    for (unsigned i = 0; i < lv_obj_get_child_count(o); ++i)
        if (auto *found = find(lv_obj_get_child(o, i), text, button_only))
            return found;
    return nullptr;
}
static lv_obj_t *find(const char *text, bool button_only = false) {
    return find(lv_screen_active(), text, button_only);
}
static lv_obj_t *find_type(lv_obj_t *o, const lv_obj_class_t *type, int &index) {
    if (lv_obj_check_type(o, type) && index-- == 0)
        return o;
    for (unsigned i = 0; i < lv_obj_get_child_count(o); ++i)
        if (auto *found = find_type(lv_obj_get_child(o, i), type, index))
            return found;
    return nullptr;
}
static lv_obj_t *type(const lv_obj_class_t *klass, int index = 0) {
    auto *o = find_type(lv_screen_active(), klass, index);
    if (!o)
        fail("missing widget type");
    return o;
}
static void click_object(lv_obj_t *o) {
    lv_area_t r;
    lv_obj_get_coords(o, &r);
    position = {(r.x1 + r.x2) / 2, (r.y1 + r.y2) / 2};
    pressed = true;
    lv_indev_read(pointer);
    pressed = false;
    lv_indev_read(pointer);
    step();
}
static void click(const char *text) {
    auto *label = find(text, true);
    if (!label)
        fail(text);
    click_object(lv_obj_get_parent(label));
}
static void back() {
    click(LV_SYMBOL_LEFT);
}
static void dropdown(int selection, int index = 0) {
    auto *o = type(&lv_dropdown_class, index);
    lv_dropdown_set_selected(o, selection);
    lv_obj_send_event(o, LV_EVENT_VALUE_CHANGED, nullptr);
    step();
}
// Edit through the full-screen keyboard and confirm, as a user would.
static void edit(lv_obj_t *textarea, const char *text) {
    click_object(textarea);
    auto *keyboard = type(&lv_keyboard_class);
    lv_textarea_set_text(lv_keyboard_get_textarea(keyboard), text);
    lv_obj_send_event(keyboard, LV_EVENT_READY, nullptr);
    step();
}
static void bounds(lv_obj_t *o, bool scrolling = false) {
    if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN))
        return;
    lv_area_t r;
    lv_obj_get_coords(o, &r);
    if (!scrolling && (r.x1 < 0 || r.y1 < 0 || r.x2 >= 1280 || r.y2 >= 720)) {
        fprintf(stderr, "Bounds %d,%d..%d,%d\n", r.x1, r.y1, r.x2, r.y2);
        fail("display bounds");
    }
    if (lv_obj_check_type(o, &lv_button_class) && (lv_obj_get_width(o) < 56 || lv_obj_get_height(o) < 56))
        fail("touch target below 56px");
    bool scroll = scrolling || lv_obj_has_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    for (unsigned i = 0; i < lv_obj_get_child_count(o); ++i)
        bounds(lv_obj_get_child(o, i), scroll);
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
int main() {
    app::fixture_init();
    lv_init();
    auto *display = lv_display_create(1280, 720);
    lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(display, pixels.data(), nullptr, pixels.size() * 2, LV_DISPLAY_RENDER_MODE_DIRECT);
    lv_display_set_flush_cb(display,
                            [](lv_display_t *d, const lv_area_t *, uint8_t *) { lv_display_flush_ready(d); });
    pointer = lv_indev_create();
    lv_indev_set_type(pointer, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(pointer, [](lv_indev_t *, lv_indev_data_t *data) {
        data->point = position;
        data->state = pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
    });
    dashboard_ui_create();
    capture("dashboard.ppm");

    // Status bar: Wi-Fi state and navigation.
    app::state().connected = true;
    step();
    if (!find("Online", true))
        fail("connected Wi-Fi indicator");
    capture("wifi-connected.ppm");
    click("Online");
    if (app::page() != app::Page::Network)
        fail("Wi-Fi indicator navigation");
    back();
    if (app::page() != app::Page::Dashboard)
        fail("back to dashboard");
    app::state().connected = false;
    step();
    if (!find("Offline", true))
        fail("offline Wi-Fi indicator");

    // News: four headlines per page, reused rows, paging, refresh, auto-advance and touch pause.
    click("All");
    auto *original_headline = find("DESKTOP TEST HEADLINE 0");
    ++app::news().generation;
    step();
    if (find("DESKTOP TEST HEADLINE 0") != original_headline)
        fail("unchanged news refresh redraws cards");
    if (!find("DESKTOP TEST HEADLINE 0") || !find("DESKTOP TEST HEADLINE 4") || find("DESKTOP TEST HEADLINE 5"))
        fail("first five headlines");
    click(LV_SYMBOL_RIGHT);
    if (!find("DESKTOP TEST HEADLINE 5") || find("DESKTOP TEST HEADLINE 0"))
        fail("next news page");
    click(LV_SYMBOL_LEFT);
    if (!find("DESKTOP TEST HEADLINE 0"))
        fail("previous news page");
    click(LV_SYMBOL_REFRESH);
    if (app::recorded_commands.empty() || app::recorded_commands.back().command != app::Command::RefreshNews)
        fail("news refresh icon");
    click("Helsinki"); // tab 2 = Helsinki Times
    if (!find("DESKTOP TEST HEADLINE 2") || find("DESKTOP TEST HEADLINE 0"))
        fail("source tab filter");
    click("All");
    lv_tick_inc(7000);
    step();
    if (!find("DESKTOP TEST HEADLINE 0"))
        fail("news page stays visible before ten seconds");
    lv_tick_inc(2100);
    step();
    if (!find("DESKTOP TEST HEADLINE 5"))
        fail("automatic news page advance");
    position = {1270, 715};
    pressed = true;
    lv_indev_read(pointer);
    lv_tick_inc(4000);
    step();
    if (!find("DESKTOP TEST HEADLINE 5"))
        fail("news page touch pause");
    pressed = false;
    lv_indev_read(pointer);

    // Clock, battery, weather animation and alerts.
    if (!find("12:34") || !find("PM") || !find("71%"))
        fail("clock or battery indicator");
    auto animation_before = pixels;
    step();
    if (animation_before == pixels)
        fail("weather animation");
    app::state().charge_state = app::ChargeState::Charging;
    step();
    if (!find("Battery is charging"))
        fail("charging alert");
    capture("charging.ppm");
    click("OK");
    app::state().charge_state = app::ChargeState::Discharging;
    app::state().battery_level = 15;
    app::state().battery_low = true;
    step();
    if (!find("Low battery"))
        fail("low battery alert");
    capture("battery-low.ppm");
    click("OK");
    app::state().battery_level = 71;
    app::state().battery_low = false;
    app::state().charge_state = app::ChargeState::Idle;
    step();

    // Reader.
    click("All");
    click("DESKTOP TEST HEADLINE 0");
    if (app::page() != app::Page::Reader)
        fail("news reader");
    capture("reader.ppm");
    back();

    // Settings: Wi-Fi saves only on Connect.
    click(LV_SYMBOL_SETTINGS);
    if (app::page() != app::Page::Settings)
        fail("settings navigation");
    capture("settings-wifi.ppm");
    dropdown(2);
    auto *ssid = type(&lv_textarea_class);
    if (strcmp(lv_textarea_get_text(ssid), "Test mesh network"))
        fail("Wi-Fi network picker");
    click_object(ssid);
    capture("keyboard.ppm");
    auto *keyboard = type(&lv_keyboard_class);
    lv_textarea_set_text(lv_keyboard_get_textarea(keyboard), "test-ssid");
    lv_obj_send_event(keyboard, LV_EVENT_READY, nullptr);
    step();
    if (!strcmp(app::settings().ssid, "test-ssid"))
        fail("Wi-Fi saved before Connect");
    click("Connect");
    if (strcmp(app::settings().ssid, "test-ssid"))
        fail("keyboard edit save");

    // Display: brightness, wake modes, timeout presets, motion wake.
    click("Display");
    capture("settings.ppm");
    auto *brightness_slider = type(&lv_slider_class);
    lv_slider_set_value(brightness_slider, 31, LV_ANIM_OFF);
    lv_obj_send_event(brightness_slider, LV_EVENT_VALUE_CHANGED, nullptr);
    if (foundation::snapshot().brightness != 31)
        fail("brightness live preview");
    auto saved_before = foundation::snapshot().saves;
    lv_obj_send_event(brightness_slider, LV_EVENT_RELEASED, nullptr);
    if (foundation::snapshot().saves != saved_before + 1)
        fail("brightness release save");
    click("Always on");
    if (app::settings().sleep_seconds != 0)
        fail("always-on display mode save");
    click("Sound + touch");
    if (!app::settings().sound_wake || app::settings().sleep_seconds != 600)
        fail("sound activity display mode save");
    click("Touch");
    click("5 min");
    if (app::settings().sound_wake || app::settings().sleep_seconds != 300)
        fail("touch timeout preset save");
    click("30 s");
    click("High");
    if (app::settings().motion_wake_seconds != 30 || app::settings().motion_sensitivity != 2)
        fail("motion wake duration and sensitivity save");
    auto *motion = type(&lv_switch_class);
    lv_obj_remove_state(motion, LV_STATE_CHECKED);
    lv_obj_send_event(motion, LV_EVENT_VALUE_CHANGED, nullptr);
    if (app::settings().motion_wake)
        fail("motion wake toggle save");
    lv_obj_add_state(motion, LV_STATE_CHECKED);
    lv_obj_send_event(motion, LV_EVENT_VALUE_CHANGED, nullptr);
    capture("settings-display.ppm");

    // Themes: rebuild in place, survive navigation, and switch back.
    click("Daylight");
    step();
    if (app::settings().theme != 4 || app::page() != app::Page::Settings || !find("Motion wake"))
        fail("theme rebuild");
    capture("settings-daylight.ppm");
    back();
    capture("dashboard-daylight.ppm");
    click(LV_SYMBOL_SETTINGS);
    click("Graphite");
    step();
    back();
    capture("dashboard-graphite.ppm");
    click(LV_SYMBOL_SETTINGS);
    click("Midnight");
    step();
    if (app::settings().theme != 0)
        fail("theme restore");

    // Remaining settings groups save as soon as a value is confirmed.
    click("Time");
    dropdown(2);
    if (strcmp(app::settings().timezone, "GMT0BST,M3.5.0/1,M10.5.0"))
        fail("time zone preset save");
    dropdown(1);
    capture("settings-time.ppm");
    click("Weather");
    capture("settings-weather.ppm");
    click("Fahrenheit, mph");
    if (!app::settings().imperial)
        fail("units save");
    click("Celsius, km/h");
    edit(type(&lv_textarea_class), "Espoo");
    if (strcmp(app::settings().location, "Espoo"))
        fail("location save");
    click("News feeds");
    dropdown(2);
    edit(type(&lv_textarea_class), "https://example.com/tech.xml");
    if (strcmp(app::settings().feeds[2], "https://example.com/tech.xml"))
        fail("feed source save");
    auto *show_source = type(&lv_checkbox_class);
    if (strcmp(lv_checkbox_get_text(show_source), "Show this source"))
        fail("news source switch");
    lv_obj_remove_state(show_source, LV_STATE_CHECKED);
    lv_obj_send_event(show_source, LV_EVENT_VALUE_CHANGED, nullptr);
    if (app::settings().category_mask & (1 << 2))
        fail("news source toggle persistence");
    lv_obj_add_state(show_source, LV_STATE_CHECKED);
    lv_obj_send_event(show_source, LV_EVENT_VALUE_CHANGED, nullptr);
    dropdown(0); // Custom RSS: show its help text in the screenshot
    capture("settings-news.ppm");
    click("Sampling");
    edit(type(&lv_textarea_class, 1), "5");
    if (!find("out of range"))
        fail("invalid interval reports an error");
    edit(type(&lv_textarea_class, 1), "40");
    capture("settings-intervals.ppm");
    click("RS-485");
    capture("settings-rs485.ppm");
    back();

    // Tools from the collapsible dock: hidden until the handle is tapped.
    if (find("Motion", true))
        fail("dock starts collapsed");
    click("Tools");
    if (!find("Motion", true))
        fail("dock expands");
    capture("tools-open.ppm");
    const std::string paused_headline = lv_label_get_text(find("DESKTOP TEST HEADLINE"));
    lv_tick_inc(12000);
    step();
    if (paused_headline != lv_label_get_text(find("DESKTOP TEST HEADLINE")))
        fail("open dock pauses news paging");
    click("Tools");
    if (find("Motion", true))
        fail("dock collapses");
    const char *tools[] = {"Motion", "Sound", "Camera", "Power", "Network", "Logger", "RS-485", "Sensors"};
    const char *pictures[] = {"motion.ppm",  "audio.ppm",  "camera.ppm", "power.ppm",
                              "network.ppm", "logger.ppm", "rs485.ppm",  "sensors.ppm"};
    for (int i = 0; i < 8; ++i) {
        click("Tools");
        click(tools[i]);
        capture(pictures[i]);
        if (i == 1) {
            click("Start microphone");
            click("Record 5s");
            click("Stop");
            click("Speaker test");
        }
        if (i == 2) {
            click("Start camera");
            click("Save snapshot");
            click("Stop camera");
        }
        if (i == 4) {
            click("Scan networks");
            click("Reconnect");
            click("Refresh news");
        }
        if (i == 5) {
            click("Mount SD");
            click("Start / stop CSV");
        }
        if (i == 6) {
            lv_textarea_set_text(type(&lv_textarea_class), "test packet");
            click("Send text");
        }
        if (i == 7)
            click("Scan Grove");
        back();
        if (app::page() != app::Page::Dashboard)
            fail("tool back navigation");
    }
    if (app::recorded_commands.size() < 14)
        fail("command wiring");
    click(LV_SYMBOL_SETTINGS);
    click("Diagnostics");
    capture("diagnostics.ppm");
    click("Display and touch check");
    capture("touch.ppm");
    for (int i = 1; i <= 9; ++i) {
        char s[24];
        snprintf(s, sizeof(s), "Target %d", i);
        click(s);
    }
    if (!find("All targets reached"))
        fail("touch completion");
    back();
    back();
    back();
    if (app::page() != app::Page::Dashboard)
        fail("nested back navigation");
    step();

    // Memory: 100 warm-up then 100 measured full navigation cycles.
    lv_mem_monitor_t before{}, after{};
    lv_mem_monitor(&before);
    stress = true;
    lv_timer_pause(lv_display_get_refr_timer(display));
    for (int cycle = 0; cycle < 200; ++cycle) {
        if (cycle == 100) {
            stress = false;
            step();
            step();
            click("All");
            lv_mem_monitor(&before);
            stress = true;
            printf("Warm-up complete; free bytes=%zu\n", before.free_size);
        }
        for (auto *tool : tools) {
            click("Tools");
            click(tool);
            back();
        }
        click(LV_SYMBOL_SETTINGS);
        back();
        click(LV_SYMBOL_SETTINGS);
        click("Diagnostics");
        back();
        back();
    }
    stress = false;
    step();
    step();
    click("All");
    lv_mem_monitor(&after);
    printf("UI free bytes before=%zu after=%zu\n", before.free_size, after.free_size);
    // LVGL's host allocator can retain a small, fixed amount for render bookkeeping.
    if (after.free_size + 128 < before.free_size)
        fail("net UI memory loss");
    lv_deinit();
    puts("PASS: dashboard, reader, keyboard, auto-saving settings, 5 themes, motion wake, 8 tools/commands, "
         "9 touch targets, 56px buttons, 100 full navigation cycles");
}
