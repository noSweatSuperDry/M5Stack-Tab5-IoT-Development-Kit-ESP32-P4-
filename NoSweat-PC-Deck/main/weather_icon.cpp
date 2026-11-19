#include "weather_icon.hpp"

namespace {

enum class Kind { Clear, Partly, Cloudy, Fog, Drizzle, Rain, Snow, Thunder };

Kind classify(int code) {
    if (code == 0)
        return Kind::Clear;
    if (code == 1 || code == 2)
        return Kind::Partly;
    if (code == 3)
        return Kind::Cloudy;
    if (code == 45 || code == 48)
        return Kind::Fog;
    if (code >= 51 && code <= 57)
        return Kind::Drizzle;
    if ((code >= 61 && code <= 67) || (code >= 80 && code <= 82))
        return Kind::Rain;
    if ((code >= 71 && code <= 77) || code == 85 || code == 86)
        return Kind::Snow;
    if (code >= 95)
        return Kind::Thunder;
    return Kind::Cloudy;
}

lv_obj_t *blob(lv_obj_t *parent, int x, int y, int w, int h, uint32_t color, int radius = LV_RADIUS_CIRCLE) {
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_radius(o, radius, 0);
    lv_obj_set_style_bg_color(o, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
    return o;
}

void sun(lv_obj_t *box, int cx, int cy, int d) {
    // Soft halo plus core.
    lv_obj_t *halo = blob(box, cx - d * 7 / 10, cy - d * 7 / 10, d * 14 / 10, d * 14 / 10, 0xFFC83D);
    lv_obj_set_style_bg_opa(halo, LV_OPA_20, 0);
    blob(box, cx - d / 2, cy - d / 2, d, d, 0xFFC83D);
}

void moon(lv_obj_t *box, int cx, int cy, int d, lv_color_t background) {
    blob(box, cx - d / 2, cy - d / 2, d, d, 0xE4E8F2);
    lv_obj_t *cut = blob(box, cx - d / 2 + d * 3 / 10, cy - d / 2 - d / 8, d, d, 0);
    lv_obj_set_style_bg_color(cut, background, 0);
}

void cloud(lv_obj_t *box, int s, int dy, uint32_t color) {
    blob(box, s * 18 / 100, s * 26 / 100 + dy, s * 34 / 100, s * 34 / 100, color);
    blob(box, s * 36 / 100, s * 14 / 100 + dy, s * 44 / 100, s * 44 / 100, color);
    blob(box, s * 10 / 100, s * 40 / 100 + dy, s * 80 / 100, s * 26 / 100, color);
}

} // namespace

void weather_icon_draw(lv_obj_t *box, int code, bool day, int s, lv_color_t background) {
    lv_obj_clean(box);
    const Kind kind = classify(code);
    const uint32_t light = 0xD5DEE8, dark = 0x8C99AA;
    switch (kind) {
    case Kind::Clear:
        if (day)
            sun(box, s / 2, s / 2, s * 46 / 100);
        else
            moon(box, s / 2, s / 2, s * 52 / 100, background);
        return;
    case Kind::Partly:
        if (day)
            sun(box, s * 64 / 100, s * 34 / 100, s * 36 / 100);
        else
            moon(box, s * 64 / 100, s * 32 / 100, s * 38 / 100, background);
        cloud(box, s, s * 10 / 100, light);
        return;
    case Kind::Cloudy:
        cloud(box, s, s * 4 / 100, light);
        return;
    case Kind::Fog:
        cloud(box, s, -s * 8 / 100, dark);
        for (int i = 0; i < 3; ++i)
            blob(box, s * (14 + i * 6) / 100, s * (66 + i * 10) / 100, s * (72 - i * 12) / 100, s * 5 / 100, light);
        return;
    case Kind::Drizzle:
    case Kind::Rain: {
        cloud(box, s, -s * 10 / 100, kind == Kind::Rain ? dark : light);
        const int drops = kind == Kind::Rain ? 4 : 3;
        for (int i = 0; i < drops; ++i) {
            const int x = s * (24 + i * (56 / drops)) / 100 + (drops == 3 ? s * 6 / 100 : 0);
            const int y = s * (66 + (i % 2) * 8) / 100;
            blob(box, x, y, s * 5 / 100, s * (kind == Kind::Rain ? 18 : 11) / 100, 0x5AB4FF);
        }
        return;
    }
    case Kind::Snow:
        cloud(box, s, -s * 10 / 100, light);
        for (int i = 0; i < 4; ++i)
            blob(box, s * (22 + i * 16) / 100, s * (68 + (i % 2) * 12) / 100, s * 9 / 100, s * 9 / 100, 0xFFFFFF);
        return;
    case Kind::Thunder: {
        cloud(box, s, -s * 10 / 100, dark);
        lv_obj_t *bolt = lv_label_create(box);
        lv_label_set_text(bolt, LV_SYMBOL_CHARGE);
        lv_obj_set_style_text_color(bolt, lv_color_hex(0xFFD23F), 0);
        lv_obj_set_style_text_font(bolt, s >= 90 ? &lv_font_montserrat_48 : &lv_font_montserrat_24, 0);
        lv_obj_align(bolt, LV_ALIGN_BOTTOM_MID, 0, 0);
        return;
    }
    }
}

const char *weather_text(int code) {
    switch (code) {
    case 0:
        return "Clear";
    case 1:
        return "Mostly clear";
    case 2:
        return "Partly cloudy";
    case 3:
        return "Overcast";
    case 45:
    case 48:
        return "Fog";
    case 51:
    case 53:
    case 55:
        return "Drizzle";
    case 56:
    case 57:
        return "Freezing drizzle";
    case 61:
    case 63:
        return "Rain";
    case 65:
        return "Heavy rain";
    case 66:
    case 67:
        return "Freezing rain";
    case 71:
    case 73:
        return "Snow";
    case 75:
        return "Heavy snow";
    case 77:
        return "Snow grains";
    case 80:
    case 81:
        return "Showers";
    case 82:
        return "Heavy showers";
    case 85:
    case 86:
        return "Snow showers";
    case 95:
        return "Thunderstorm";
    case 96:
    case 99:
        return "Thunder & hail";
    default:
        return "Unknown";
    }
}
