#include <algorithm>
#include <cstdio>
#include "parama/apps/apps.hpp"
namespace parama::apps {
using namespace ui;
namespace {
constexpr Color kWhite = rgb(0xffffff), kGrey = rgb(0xa9a9b2), kLine = rgb(0x3A3A42), kPlain = rgb(0x2A2A31);
constexpr unsigned kWeekdays = 0x1f, kWeekend = 0x60, kEveryDay = 0x7f;
constexpr std::size_t kMaxAlarms = 50;
constexpr float kTimer = 300;
std::string two(int v) {
    char t[8];
    std::snprintf(t, sizeof t, "%02d", v);
    return t;
}
std::string clock_text(int minute) { return two((minute / 60) % 24) + ":" + two(minute % 60); }
// 0 is Monday. The date string starts with the day's name.
int weekday(const std::string& date) {
    constexpr const char* names[] = {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};
    for (int i = 0; i < 7; ++i) if (date.starts_with(names[i])) return i;
    return 0;
}
int minute_now(float hour) { return static_cast<int>(hour * 60 + 0.5f) % (24 * 60); }
} // namespace
Clock::Clock() {
    alarms_ = {{7 * 60, kWeekdays, "Weekdays", true}, {7 * 60 + 30, 0, "Tomorrow only", false},
               {9 * 60 + 15, kWeekend, "Saturday and Sunday", true}, {21 * 60 + 30, kEveryDay, "Every day, call home", true}};
}
std::string Clock::next_alarm() {
    const int now = minute_now(device().hour), today = weekday(device().date);
    int best = -1;
    for (const Alarm& a : alarms_) {
        if (!a.on) continue;
        for (int ahead = 0; ahead <= 7; ++ahead) {
            if (a.days != 0 && !(a.days & (1u << ((today + ahead) % 7)))) continue;
            const int wait = ahead * 24 * 60 + a.minute - now;
            if (wait <= 0) continue;
            if (best < 0 || wait < best) best = wait;
            break;
        }
    }
    if (best < 0) return "No alarm is on";
    const int hours = best / 60, minutes = best % 60;
    std::string text = "in ";
    if (hours > 0) text += std::to_string(hours) + (hours == 1 ? " hour " : " hours ");
    return text + std::to_string(minutes) + (minutes == 1 ? " minute" : " minutes");
}
bool Clock::back() {
    if (menu_) menu_ = false;
    else if (editing_) editing_ = false;
    else if (selecting_) selecting_ = false;
    else return false;
    return true;
}
void Clock::tick(float seconds) {
    if (!running_) return;
    left_ = std::max(0.0f, left_ - seconds);
    if (left_ <= 0) running_ = false;
}
float Clock::next_change() const { return running_ ? 0.25f : std::numeric_limits<float>::infinity(); }
void Clock::editor(Frame& f, Rect area) {
    header(f, area, "Clock", {"New alarm"});
    f.text_centre(clock_text(draft_.minute), area.centre().x, area.y + 200, {96, Weight::thin, kWhite, -2});
    auto pair = [&](float y, const char* what, int step) {
        const Rect less{area.x + 20, y, 170, 52}, more{area.x + area.w - 190, y, 170, 52};
        draw_button(f, less, std::string(what) + " −");
        draw_button(f, more, std::string(what) + " +");
        f.spot(std::string("Earlier ") + what, less, [this, step] { draft_.minute = (draft_.minute - step + 1440) % 1440; });
        f.spot(std::string("Later ") + what, more, [this, step] { draft_.minute = (draft_.minute + step) % 1440; });
    };
    pair(area.y + 240, "hour", 60);
    pair(area.y + 304, "minute", 5);
    const std::pair<unsigned, const char*> repeats[] = {{0, "Once"}, {kWeekdays, "Weekdays"}, {kWeekend, "Saturday and Sunday"}, {kEveryDay, "Every day"}};
    float y = area.y + 380;
    for (const auto& [days, name] : repeats) {
        f.text(name, area.x + 20, y + 26, {22, Weight::light, draft_.days == days ? kWhite : kGrey});
        if (draft_.days == days) f.icon(Icon::check, {area.right() - 48, y + 6, 28, 28}, kWhite);
        f.spot(name, {area.x, y, area.w, 42}, [this, days, label = std::string(name)] { draft_.days = days; draft_.label = label; });
        y += 42;
    }
    const Rect save{area.x + 20, area.bottom() - 66, area.w - 40, 52};
    draw_button(f, save, "Save");
    f.spot("Save", save, [this] {
        if (alarms_.size() < kMaxAlarms) alarms_.push_back(draft_);
        std::ranges::sort(alarms_, {}, &Alarm::minute);
        editing_ = false;
    });
}
void Clock::build(Frame& f, Rect area) {
    if (editing_) return editor(f, area);
    header(f, area, "Clock", {"Alarms", "World", "Timer"});
    const float scale = f.device().text_scale, top = area.y + 92;
    const float bottom = area.bottom() - (page() == 0 ? kCommands : 0);
    if (page() == 0) {
        Frame body = scrolled(f, {area.x, top, area.w, bottom - top}, (60 + 103 * static_cast<float>(alarms_.size())) * scale);
        const std::string next = next_alarm();
        body.text(next.starts_with("in ") ? "Next alarm " + next : next, area.x + 20, area.y + 121, {18, Weight::regular, kWhite});
        float y = area.y + 142;
        for (std::size_t i = 0; i < alarms_.size(); ++i) {
            const Alarm& a = alarms_[i];
            const Color ink = a.on ? kWhite : kGrey;
            body.fill({area.x + 20, y, area.w - 40, 1}, kLine);
            body.text(clock_text(a.minute), area.x + 20, y + 56 * scale, {54, Weight::thin, ink, -1});
            body.text(a.label, area.x + 20, y + 86 * scale, {17, Weight::regular, ink});
            const Rect knob{area.right() - 78, y + 38, 58, 28};
            if (selecting_) {
                body.icon(Icon::trash, {knob.x + 17, knob.y + 2, 24, 24}, kWhite);
                body.spot("Delete alarm " + clock_text(a.minute), {area.x, y, area.w, 100 * scale}, [this, i] { alarms_.erase(alarms_.begin() + static_cast<std::ptrdiff_t>(i)); });
            } else {
                draw_switch(body, knob, a.on);
                body.spot("Alarm " + clock_text(a.minute) + (a.on ? ", on" : ", off"), {area.x, y, area.w, 100 * scale}, [this, i] { alarms_[i].on = !alarms_[i].on; });
            }
            y += 103 * scale;
        }
        commands(f, area, {{Icon::plus, "New alarm", [this] { draft_ = {7 * 60, 0, "Once", true}; editing_ = true; }},
                           {selecting_ ? Icon::close : Icon::check, selecting_ ? "Done" : "Select", [this] { selecting_ = !selecting_; }},
                           {Icon::more, "More", [this] { menu_ = !menu_; }}});
        if (menu_) {
            const Rect sheet{area.x, area.bottom() - kCommands - 56, area.w, 56};
            f.fill(sheet, kPlain);
            f.text("Turn every alarm off", area.x + 20, sheet.y + 35, {19, Weight::regular, kWhite});
            f.spot("Turn every alarm off", sheet, [this] { for (Alarm& a : alarms_) a.on = false; menu_ = false; });
        }
    } else if (page() == 1) {
        const std::pair<const char*, int> cities[] = {{"Here", 0}, {"London", -330}, {"New York", -630}, {"Tokyo", 210}};
        float y = area.y + 142;
        const int now = minute_now(f.device().hour);
        for (const auto& [city, offset] : cities) {
            const int there = now + offset;
            f.fill({area.x + 20, y, area.w - 40, 1}, kLine);
            f.text(city, area.x + 20, y + 34 * scale, {22, Weight::light, kWhite});
            f.text(there < 0 ? "Yesterday" : there >= 1440 ? "Tomorrow" : "Today", area.x + 20, y + 56 * scale, {16, Weight::regular, kGrey});
            f.text_right(clock_text((there + 1440) % 1440), area.right() - 20, y + 50 * scale, {44, Weight::thin, kWhite, -1});
            f.spot(city, {area.x, y, area.w, 70 * scale});
            y += 74 * scale;
        }
    } else {
        const int left = static_cast<int>(std::ceil(left_));
        f.text_centre(two(left / 60) + ":" + two(left % 60), area.centre().x, area.y + 290, {120, Weight::thin, kWhite, -3});
        f.text_centre(left == 0 ? "Time is up" : "Five minute timer", area.centre().x, area.y + 336, {18, Weight::regular, kGrey});
        const Rect start{area.x + 20, area.y + 400, (area.w - 50) / 2, 52}, reset{area.x + 30 + (area.w - 50) / 2, area.y + 400, (area.w - 50) / 2, 52};
        draw_button(f, start, running_ ? "Pause" : "Start");
        draw_button(f, reset, "Reset");
        f.spot(running_ ? "Pause timer" : "Start timer", start, [this] {
            if (left_ <= 0) left_ = kTimer;
            running_ = !running_;
        });
        f.spot("Reset timer", reset, [this] { running_ = false; left_ = kTimer; });
    }
}
bool Clock::card(Frame& f, Rect area) {
    f.fill(area, rgb(0x1C1C21));
    f.text(device().clock, area.x + 16, area.y + 80, {64, Weight::thin, kWhite, -1});
    const std::string next = next_alarm();
    f.text(next.starts_with("in ") ? "Alarm " + next : next, area.x + 16, area.y + 116, {17, Weight::regular, kWhite});
    return true;
}
} // namespace parama::apps
