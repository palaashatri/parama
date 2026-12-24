#include <algorithm>
#include "parama/apps/apps.hpp"
namespace parama::apps {
using namespace ui;
using policy::Answer;
using policy::Permission;
namespace {
constexpr Color kWhite = rgb(0xffffff), kGrey = rgb(0xa9a9b2), kLine = rgb(0x3A3A42);
constexpr std::uint32_t kAccents[] = {0x6D45E6, 0x1F5FE0, 0x0B7A55, 0xC2410C};
constexpr const char* kAccentNames[] = {"Violet", "Blue", "Green", "Orange"};
constexpr const char* kWallpapers[] = {"Picture", "Hills", "Sea", "Northern lights", "City in rain"};
constexpr float kScales[] = {1.0f, 1.15f, 1.3f};
constexpr const char* kScaleNames[] = {"Normal text", "Large text", "Larger text"};
struct Kind {
    Permission what;
    const char* name;
};
constexpr Kind kKinds[] = {{Permission::photos, "Photos"}, {Permission::internet, "Internet"}, {Permission::microphone, "Microphone"},
                           {Permission::camera, "Camera"}, {Permission::contacts, "Contacts"}, {Permission::other_files, "Other apps’ files"}};
std::string accent_name(Color c) {
    for (std::size_t i = 0; i < std::size(kAccents); ++i) {
        const Color a = rgb(kAccents[i]);
        if (a.r == c.r && a.g == c.g && a.b == c.b) return kAccentNames[i];
    }
    return "Custom";
}
std::string scale_name(float scale) { return scale > 1.22f ? "larger text" : scale > 1.05f ? "large text" : "normal text"; }
} // namespace
void Settings::open(Screen s) {
    parent_ = screen_ == Screen::access && s == Screen::access ? parent_ : screen_;
    screen_ = s;
    confirm_ = false;
    scroll_to_top();
}
bool Settings::back() {
    if (confirm_) { confirm_ = false; return true; }
    if (screen_ == Screen::root) return false;
    screen_ = screen_ == Screen::access ? parent_ : Screen::root;
    parent_ = Screen::root;
    scroll_to_top();
    return true;
}
std::vector<std::string> Settings::contents() const {
    return {"Wi-Fi", "Bluetooth", "Mobile network", "Start and colour", "Display and text size", "Sound", "Monitor and desktop", "What apps can use", "Storage"};
}
void Settings::show(std::string_view name) {
    const auto names = contents();
    constexpr Screen screens[] = {Screen::wifi, Screen::bluetooth, Screen::mobile, Screen::colour, Screen::display, Screen::sound, Screen::monitor, Screen::apps, Screen::storage};
    for (std::size_t i = 0; i < names.size(); ++i)
        if (names[i] == name) { screen_ = screens[i]; parent_ = Screen::root; confirm_ = false; scroll_to_top(); }
}
void Settings::show_app(int app) {
    app_ = app;
    screen_ = Screen::access;
    parent_ = Screen::root;
    confirm_ = false;
    scroll_to_top();
}
float Settings::row(Frame& f, Rect area, float y, std::string_view title, std::string_view detail, std::string name, std::function<void()> tap) {
    const float scale = f.device().text_scale;
    f.text(title, area.x + 20, y + 23.6f * scale, {27, Weight::light, kWhite});
    f.text(detail, area.x + 20, y + 45.3f * scale, {16, Weight::regular, kGrey});
    if (tap) f.spot(std::move(name), {area.x, y - 4, area.w, 62 * scale}, std::move(tap));
    return y + 68 * scale;
}
float Settings::toggle(Frame& f, Rect area, float y, std::string_view title, std::string_view detail, bool on, std::function<void()> flip) {
    const float scale = f.device().text_scale;
    f.fill({area.x + 20, y, area.w - 40, 1}, kLine);
    f.text(title, area.x + 20, y + 33 * scale, {22, Weight::light, kWhite});
    f.text(detail, area.x + 20, y + 55 * scale, {16, Weight::regular, kGrey});
    const Rect knob{area.right() - 78, y + 22, 58, 28};
    draw_switch(f, knob, on);
    f.spot(std::string(title) + (on ? ", on" : ", off"), {area.x, y, area.w, 72 * scale}, std::move(flip));
    return y + 72 * scale;
}
void Settings::root(Frame& f, Rect area) {
    header(f, area, "Settings", {"System", "Apps"});
    const Device& d = f.device();
    const float top = area.y + 100;
    const bool apps = page() == 1;
    const float rows = apps ? static_cast<float>(directory_.installed().size()) * 56 : 9.0f * 68;
    Frame body = scrolled(f, {area.x, top, area.w, area.bottom() - top}, (rows + 30) * d.text_scale);
    float y = area.y + 114;
    if (apps) {
        for (const Info& info : directory_.installed()) {
            const Rect badge{area.x + 20, y, 44, 44};
            body.fill(badge, d.accent);
            body.icon(info.icon, badge.inset(9), kWhite);
            body.text(info.name, badge.right() + 14, y + 29, {22, Weight::light, kWhite});
            body.spot(info.name, {area.x, y - 4, area.w, 52}, [this, id = info.id] { app_ = id; open(Screen::access); });
            y += 56 * d.text_scale;
        }
        return;
    }
    const std::string brightness = std::to_string(static_cast<int>(std::lround(d.brightness * 100))) + "% brightness, " + scale_name(d.text_scale);
    const std::string sound = "Ringer " + std::to_string(d.ringer) + ", alarms " + std::to_string(d.alarm_volume);
    const int asked = policy_.apps_that_asked();
    const std::string asked_text = asked == 0 ? "Nothing has asked" : asked == 1 ? "1 app has asked for something" : std::to_string(asked) + " apps have asked for something";
    const std::pair<std::string, Screen> all[] = {
        {d.flight ? "Off in flight mode" : d.wifi ? "Connected to Home" : "Off", Screen::wifi},
        {d.bluetooth ? "On" : "Off", Screen::bluetooth},
        {"No SIM card", Screen::mobile},
        {accent_name(d.accent) + (d.start_wallpaper ? ", wallpaper behind Start" : ", black background"), Screen::colour},
        {brightness, Screen::display},
        {sound, Screen::sound},
        {"Opens when a monitor is connected", Screen::monitor},
        {asked_text, Screen::apps},
        {"38 GB free of 64 GB", Screen::storage},
    };
    const auto names = contents();
    for (std::size_t i = 0; i < std::size(all); ++i)
        y = row(body, area, y, names[i], all[i].first, names[i], [this, s = all[i].second] { open(s); });
}
void Settings::access(Frame& f, Rect area) {
    const auto installed = directory_.installed();
    const auto info = std::ranges::find(installed, app_, &Info::id);
    if (info == installed.end()) { screen_ = parent_; return; }
    const float scale = f.device().text_scale;
    header(f, area, "What apps can use", {info->name});
    const float top = area.y + 92, buttons = area.bottom() - 66;
    int rows = 1;
    for (const Kind& k : kKinds) rows += (info->asks & asks(k.what)) != 0;
    Frame body = scrolled(f, {area.x, top, area.w, buttons - 8 - top}, (100 + 72 * static_cast<float>(rows)) * scale);
    body.paragraph(info->name + " can only reach what is switched on here. Turn something off and it stops straight away.",
                   area.x + 20, area.y + 117, area.w - 40, 5, 25.3f, {18, Weight::regular, kWhite, -0.28f}); // stands in for kerning
    float y = area.y + 190 * scale;
    body.fill({area.x + 20, y, area.w - 40, 1}, kLine);
    body.text("Its own " + std::string(info->name == "Notes" ? "notes" : "files"), area.x + 20, y + 33 * scale, {22, Weight::light, kWhite});
    body.text("Always on", area.x + 20, y + 55 * scale, {16, Weight::regular, kGrey});
    body.icon(Icon::check, {area.right() - 48, y + 23, 28, 28}, kWhite);
    y += 73 * scale;
    for (const Kind& k : kKinds) {
        if (!(info->asks & asks(k.what))) continue;
        const Answer answer = policy_.state(app_, k.what);
        const std::string_view used = policy_.last_used(app_, k.what);
        std::string detail;
        if (answer == Answer::never_asked) detail = "Never asked";
        else if (answer == Answer::refused) detail = used.empty() ? "Asked once, you said no" : "Turned off";
        else if (k.what == Permission::photos) detail = "Only the ones you pick";
        else detail = used.empty() ? "Not used yet" : "Used " + std::string(used);
        y = toggle(body, area, y, k.name, detail, answer == Answer::allowed, [this, what = k.what, answer] {
            policy_.set(app_, what, answer != Answer::allowed);
        });
    }
    const float half = (area.w - 50) / 2;
    const Rect left{area.x + 20, buttons, half, 52}, right{area.x + 30 + half, buttons, half, 52};
    if (confirm_) {
        f.fill({area.x, buttons - 46, area.w, 40}, rgb(0x000000));
        f.text("Uninstall " + info->name + "? Its data is deleted.", area.x + 20, buttons - 18, {18, Weight::regular, kWhite});
        draw_button(f, left, "Keep");
        draw_button(f, right, "Uninstall");
        f.spot("Keep", left, [this] { confirm_ = false; });
        f.spot("Yes, uninstall", right, [this, id = app_] {
            confirm_ = false;
            directory_.uninstall(id);
            policy_.forget(id);
            screen_ = parent_;
        });
        return;
    }
    draw_button(f, left, "Stop " + info->name);
    f.spot("Stop " + info->name, left, [this, id = app_] { directory_.stop(id); });
    draw_button(f, right, "Uninstall");
    f.spot("Uninstall", right, [this] { confirm_ = true; });
}
void Settings::build(Frame& f, Rect area) {
    if (screen_ == Screen::root) return root(f, area);
    if (screen_ == Screen::access) return access(f, area);
    const Device& d = f.device();
    const float scale = d.text_scale;
    const char* title = "";
    switch (screen_) {
    case Screen::wifi: title = "Wi-Fi"; break;
    case Screen::bluetooth: title = "Bluetooth"; break;
    case Screen::mobile: title = "Mobile"; break;
    case Screen::colour: title = "Colour"; break;
    case Screen::display: title = "Display"; break;
    case Screen::sound: title = "Sound"; break;
    case Screen::monitor: title = "Monitor"; break;
    case Screen::apps: title = "Apps"; break;
    case Screen::storage: title = "Storage"; break;
    default: break;
    }
    header(f, area, screen_ == Screen::apps ? "What apps can use" : "Settings", {title});
    const float top = area.y + 92;
    const auto installed = directory_.installed();
    float height = 560 * scale;
    if (screen_ == Screen::apps) height = static_cast<float>(installed.size()) * 68 * scale + 40;
    Frame body = scrolled(f, {area.x, top, area.w, area.bottom() - top}, height);
    float y = area.y + 108;
    auto note = [&](std::string_view text) {
        y = body.paragraph(text, area.x + 20, y + 20, area.w - 40, 4, 25, {18, Weight::regular, kGrey});
    };
    auto heading = [&](std::string_view text) {
        body.text(text, area.x + 20, y + 20 * scale, {18, Weight::semibold, kWhite});
        y += 32 * scale;
    };
    auto choice = [&](std::string_view label, bool on, std::function<void()> pick) {
        body.text(label, area.x + 20, y + 26 * scale, {22, Weight::light, on ? kWhite : kGrey});
        if (on) body.icon(Icon::check, {area.right() - 48, y + 6, 28, 28}, kWhite);
        body.spot(std::string(label), {area.x, y, area.w, 42 * scale}, std::move(pick));
        y += 42 * scale;
    };
    auto stepper = [&](const char* label, int& value) {
        const std::string name = label;
        body.text(name + " " + std::to_string(value), area.x + 20, y + 30 * scale, {22, Weight::light, kWhite});
        const Rect less{area.right() - 128, y + 2, 50, 44}, more{area.right() - 70, y + 2, 50, 44};
        draw_button(body, less, "−");
        draw_button(body, more, "+");
        body.spot(name + " quieter", less, [&value] { value = std::max(0, value - 1); });
        body.spot(name + " louder", more, [&value] { value = std::min(10, value + 1); });
        y += 60 * scale;
    };
    Device& own = device();
    switch (screen_) {
    case Screen::wifi:
        y = toggle(body, area, y, "Wi-Fi", own.wifi ? "Connected to Home" : "Off", own.wifi, [&own] { own.wifi = !own.wifi; if (own.wifi) own.flight = false; });
        note("This preview has no radio: the switch only changes what PARAMA shows.");
        break;
    case Screen::bluetooth:
        y = toggle(body, area, y, "Bluetooth", own.bluetooth ? "On" : "Off", own.bluetooth, [&own] { own.bluetooth = !own.bluetooth; if (own.bluetooth) own.flight = false; });
        note("This preview has no radio: the switch only changes what PARAMA shows.");
        break;
    case Screen::mobile:
        note("No SIM card.");
        break;
    case Screen::colour:
        heading("Accent");
        for (std::size_t i = 0; i < std::size(kAccents); ++i) {
            const Color colour = rgb(kAccents[i]);
            body.fill({area.x + 250, y + 8, 26, 26}, colour);
            choice(kAccentNames[i], accent_name(own.accent) == kAccentNames[i], [&own, colour] { own.accent = colour; });
        }
        y += 8;
        y = toggle(body, area, y, "Wallpaper behind Start", own.start_wallpaper ? "Shown" : "Black", own.start_wallpaper, [&own] { own.start_wallpaper = !own.start_wallpaper; });
        heading("Wallpaper");
        for (int i = 0; i < static_cast<int>(std::size(kWallpapers)); ++i)
            choice(kWallpapers[i], own.wallpaper == i, [&own, i] { own.wallpaper = i; });
        break;
    case Screen::display: {
        const int percent = static_cast<int>(std::lround(own.brightness * 100));
        body.text("Brightness", area.x + 20, y + 16, {17, Weight::regular, kWhite});
        body.text_right(std::to_string(percent) + "%", area.right() - 20, y + 16, {17, Weight::regular, kWhite});
        const Rect bar{area.x + 20, y + 32, area.w - 40, 14};
        body.fill(bar, kLine);
        body.fill({bar.x, bar.y, bar.w * own.brightness, bar.h}, kWhite);
        const float step = bar.w / 20;
        for (int i = 0; i < 20; ++i) {
            const float level = static_cast<float>(i + 1) / 20;
            body.spot(i == 19 ? "Brightness full" : "Brightness " + std::to_string((i + 1) * 5) + "%", {bar.x + step * static_cast<float>(i), bar.y - 14, step, 42},
                      [&own, level] { own.brightness = level; });
        }
        y += 66;
        heading("Text size");
        for (std::size_t i = 0; i < std::size(kScales); ++i)
            choice(kScaleNames[i], std::fabs(own.text_scale - kScales[i]) < 0.01f, [&own, i] { own.text_scale = kScales[i]; });
        y += 8;
        y = toggle(body, area, y, "Reduce motion", "No page turns, flips or moving wallpaper", own.reduce_motion, [&own] { own.reduce_motion = !own.reduce_motion; });
        y = toggle(body, area, y, "Navigation buttons", "Off: swipe up for Start, in from a side to go back", own.nav_buttons, [&own] { own.nav_buttons = !own.nav_buttons; });
        break;
    }
    case Screen::sound:
        stepper("Ringer", own.ringer);
        stepper("Alarms", own.alarm_volume);
        note("This preview makes no sound.");
        break;
    case Screen::monitor:
        note("Desktop mode opens when a monitor is connected. The apps you have open appear there as windows, without starting again.");
        break;
    case Screen::apps:
        for (const Info& info : installed) {
            if (info.asks == 0) continue;
            std::string detail;
            for (const Kind& k : kKinds)
                if (policy_.state(info.id, k.what) == Answer::allowed) detail += (detail.empty() ? "" : ", ") + std::string(k.name);
            y = row(body, area, y, info.name, detail.empty() ? "Nothing" : detail, info.name, [this, id = info.id] { app_ = id; open(Screen::access); });
        }
        break;
    case Screen::storage:
        note("38 GB free of 64 GB. These are sample figures: the preview has no disk.");
        break;
    default: break;
    }
}
} // namespace parama::apps
