#include <algorithm>
#include <cstdio>
#include "parama/apps/organiser.hpp"
namespace parama::apps {
using namespace ui;
namespace {
constexpr Color kWhite = rgb(0xffffff), kGrey = rgb(0xa9a9b2), kPanel = rgb(0x1C1C21), kPlain = rgb(0x2A2A31);
constexpr const char* kMonths[] = {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"};
std::string clock_of(int minute) {
    char text[8];
    std::snprintf(text, sizeof text, "%02d:%02d", minute / 60, minute % 60);
    return text;
}
std::string day_of(Date d) { return std::to_string(d.day) + " " + kMonths[d.month - 1]; }
bool real(Date d) {
    return d.year >= Calendar::kFirstYear && d.year <= Calendar::kLastYear && d.month >= 1 && d.month <= 12 && d.day >= 1 && d.day <= days_in(d.year, d.month);
}
} // namespace
int days_in(int year, int month) {
    constexpr int kDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    const bool leap = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
    return month == 2 && leap ? 29 : kDays[std::clamp(month, 1, 12) - 1];
}
int weekday(Date d) { // Sakamoto's method, moved so that Monday is 0
    constexpr int kShift[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    const int y = d.year - (d.month < 3);
    return (y + y / 4 - y / 100 + y / 400 + kShift[std::clamp(d.month, 1, 12) - 1] + d.day + 6) % 7;
}
Date Calendar::today() const {
    const Device& d = const_cast<Calendar*>(this)->device();
    const Date now{d.year, d.month, d.day};
    return real(now) ? now : Date{};
}
// Left on today, it follows the day; moved elsewhere, it stays there.
void Calendar::follow() {
    const Date now = today();
    if (now == seen_today_) return;
    if (chosen_ == seen_today_ || !real(chosen_)) chosen_ = now;
    seen_today_ = now;
}
bool Calendar::add(Date date, int minute, std::string title) {
    if (events_.size() >= kMaxEvents || !real(date) || minute < 0 || minute >= 24 * 60) return false;
    if (title.size() > kMaxTitle) {
        title.resize(kMaxTitle);
        while (!title.empty() && (static_cast<unsigned char>(title.back()) & 0xc0) == 0x80) title.pop_back();
        if (!title.empty() && static_cast<unsigned char>(title.back()) >= 0xc0) title.pop_back();
    }
    if (title.empty()) return false;
    const auto at = std::ranges::upper_bound(events_, std::pair{date, minute}, {}, [](const Event& e) { return std::pair{e.date, e.minute}; });
    events_.insert(at, Event{date, minute, std::move(title)});
    if (changed) changed();
    return true;
}
std::vector<Calendar::Event> Calendar::upcoming(Date from, std::size_t most) const {
    std::vector<Event> next;
    for (const Event& e : events_)
        if (e.date >= from && next.size() < most) next.push_back(e);
    return next;
}
void Calendar::turn(int months) {
    int at = chosen_.year * 12 + chosen_.month - 1 + months;
    at = std::clamp(at, kFirstYear * 12, kLastYear * 12 + 11);
    chosen_ = {at / 12, at % 12 + 1, 1};
    scroll_to_top();
}
void Calendar::type(std::string_view text) {
    if (!editing_ || text == "\n") return;
    if (title_.size() + text.size() <= kMaxTitle) title_ += text;
}
void Calendar::backspace() {
    if (!editing_) return;
    while (title_.size() > 1 && (static_cast<unsigned char>(title_.back()) & 0xc0) == 0x80) title_.pop_back();
    if (!title_.empty()) title_.pop_back();
}
bool Calendar::back() {
    if (removing_ >= 0) removing_ = -1;
    else if (editing_) editing_ = false;
    else return false;
    return true;
}
void Calendar::crashed() {
    editing_ = false;
    removing_ = -1;
    title_.clear();
    seen_today_ = {};
    chosen_ = {};
    scroll_to_top();
}
std::vector<std::string> Calendar::contents() const {
    std::vector<std::string> names;
    for (const Event& e : events_) names.push_back(e.title);
    return names;
}
void Calendar::show(std::string_view name) {
    follow();
    for (const Event& e : events_)
        if (e.title == name) { chosen_ = e.date; editing_ = false; removing_ = -1; show_page(0); return; }
}
float Calendar::agenda(Frame& body, Rect area, float y, const std::vector<Event>& events, bool dated) {
    const float scale = body.device().text_scale, row = 56 * scale;
    for (const Event& e : events) {
        const std::string when = (dated ? day_of(e.date) + ", " : std::string()) + clock_of(e.minute);
        body.fill({area.x + 20, y + 4, 4, row - 14}, body.device().accent);
        body.paragraph(e.title, area.x + 34, y + 22 * scale, area.w - 54, 1, 20, {20, Weight::regular, kWhite});
        body.text(when, area.x + 34, y + 43 * scale, {15, Weight::regular, kGrey});
        body.spot(e.title + ", " + when, {area.x, y, area.w, row - 4}, [this, chosen = e] {
            for (std::size_t i = 0; i < events_.size(); ++i)
                if (events_[i].date == chosen.date && events_[i].minute == chosen.minute && events_[i].title == chosen.title) { removing_ = static_cast<int>(i); return; }
        });
        y += row;
    }
    return y;
}
void Calendar::month(Frame& f, Rect area) {
    const float scale = f.device().text_scale;
    header(f, area, "Calendar", {"Month", "Coming up"});
    const Rect rest{area.x, area.y + 94, area.w, area.h - 94 - kCommands};
    if (page() == 1) {
        const auto next = upcoming(today(), 100);
        Frame body = scrolled(f, rest, 16 + 56 * scale * static_cast<float>(next.size()));
        agenda(body, area, rest.y + 8, next, true);
        if (next.empty()) body.text("Nothing coming up", area.x + 20, rest.y + 30, {20, Weight::light, kGrey});
    } else {
        std::vector<Event> day;
        for (const Event& e : events_) if (e.date == chosen_) day.push_back(e);
        const float wide = std::min(area.w, 420.0f), cell = (wide - 24) / 7, high = std::clamp((area.h - 250) / 6, 26.0f, 46.0f);
        const float grid = 40 + 20 + 6 * high;
        Frame body = scrolled(f, rest, grid + 16 + 56 * scale * static_cast<float>(day.size()));
        const float left = area.x + 12;
        float y = rest.y;
        body.text(std::string(kMonths[chosen_.month - 1]) + " " + std::to_string(chosen_.year), area.x + 20, y + 28, {22, Weight::light, kWhite});
        const Rect before{left + wide - 120, y, 48, 40}, after{left + wide - 68, y, 48, 40};
        body.text_centre("‹", before.centre().x, y + 30, {30, Weight::light, kWhite});
        body.text_centre("›", after.centre().x, y + 30, {30, Weight::light, kWhite});
        body.spot("Previous month", before, [this] { turn(-1); });
        body.spot("Next month", after, [this] { turn(1); });
        y += 40;
        const char* names[] = {"Mo", "Tu", "We", "Th", "Fr", "Sa", "Su"};
        for (int i = 0; i < 7; ++i) body.text_centre(names[i], left + cell * (static_cast<float>(i) + 0.5f), y + 14, {13, Weight::regular, kGrey});
        y += 20;
        const int first = weekday({chosen_.year, chosen_.month, 1}), count = days_in(chosen_.year, chosen_.month);
        for (int d = 1; d <= count; ++d) {
            const int at = first + d - 1;
            const Date date{chosen_.year, chosen_.month, d};
            const Rect r{left + cell * static_cast<float>(at % 7), y + high * static_cast<float>(at / 7), cell, high};
            const auto events = std::ranges::count_if(events_, [date](const Event& e) { return e.date == date; });
            const bool is_today = date == today(), picked = date == chosen_;
            if (picked) body.fill(r.inset(2), f.device().accent);
            else if (is_today) body.outline(r.inset(2), 2, f.device().accent);
            body.text_centre(std::to_string(d), r.centre().x, r.centre().y + 5, {17, is_today ? Weight::semibold : Weight::regular, kWhite});
            if (events > 0) body.fill({r.centre().x - 6, r.bottom() - 7, 12, 2}, kWhite);
            std::string name = day_of(date);
            if (is_today) name += ", today";
            if (events > 0) name += ", " + std::to_string(events) + (events == 1 ? " event" : " events");
            body.spot(std::move(name), r, [this, date] { chosen_ = date; });
        }
        agenda(body, area, rest.y + grid + 8, day, false);
    }
    commands(f, area, {{Icon::plus, "New event", [this] { editing_ = true; title_.clear(); minute_ = 9 * 60; scroll_to_top(); }},
                       {Icon::calendar, "Today", [this] { chosen_ = today(); show_page(0); scroll_to_top(); }}});
}
void Calendar::editor(Frame& f, Rect area) {
    f.text("New event", area.x + 20, area.y + 30, {24, Weight::light, kWhite});
    f.text(day_of(chosen_), area.x + 20, area.y + 52, {15, Weight::regular, kGrey});
    const float keys = area.bottom() - Keyboard::kHeight;
    // What does not fit above the keyboard is reached by closing it with Save.
    const bool low = area.h < 420;
    const Rect field{area.x + 20, area.y + 62, area.w - (low ? 110.0f : 40.0f), 40};
    f.outline(field, 2, kWhite);
    const float end = f.text(title_, field.x + 10, field.y + 26, {18, Weight::regular, kWhite});
    f.fill({end + 2, field.y + 10, 2, 20}, f.device().accent);
    f.spot("Title field", field);
    auto save = [this] {
        if (!add(chosen_, minute_, title_)) return;
        editing_ = false;
    };
    const Rect done{low ? field.right() + 10 : area.right() - 130, low ? field.y : keys - 52, low ? 60.0f : 110.0f, 40};
    draw_button(f, done, "Save");
    f.spot("Save", done, save);
    if (!low) {
        const float y = area.y + 118;
        f.text(clock_of(minute_), area.x + 20, y + 36, {40, Weight::thin, kWhite});
        const std::pair<const char*, int> steps[] = {{"Earlier hour", -60}, {"Later hour", 60}, {"Earlier minutes", -15}, {"Later minutes", 15}};
        const char* labels[] = {"−1 h", "+1 h", "−15", "+15"};
        const float left = area.x + 140, w = (area.right() - 20 - left) / 4;
        for (std::size_t i = 0; i < 4; ++i) {
            const Rect r{left + w * static_cast<float>(i) + 2, y + 6, w - 4, 40};
            f.fill(r, kPanel);
            f.text_centre(labels[i], r.centre().x, r.y + 26, {16, Weight::regular, kWhite});
            f.spot(steps[i].first, r, [this, by = steps[i].second] { minute_ = (minute_ + by + 24 * 60) % (24 * 60); });
        }
    }
    keyboard_.build(f, {area.x, keys, area.w, Keyboard::kHeight}, [this, save](std::string_view text) { if (text == "\n") save(); else type(text); }, [this] { backspace(); });
}
void Calendar::build(Frame& f, Rect area) {
    follow();
    if (editing_) return editor(f, area);
    month(f, area);
    if (removing_ >= static_cast<int>(events_.size())) removing_ = -1;
    if (removing_ < 0) return;
    f.spot("Close", area, [this] { removing_ = -1; });
    const Rect box{area.x, area.bottom() - 140, area.w, 140};
    f.fill(box, kPlain);
    f.text("Delete this event?", box.x + 20, box.y + 32, {20, Weight::semibold, kWhite});
    f.paragraph(events_[static_cast<std::size_t>(removing_)].title, box.x + 20, box.y + 58, box.w - 40, 1, 20, {16, Weight::regular, kGrey});
    const Rect keep{box.x + 20, box.y + 80, box.w / 2 - 26, 44}, drop{box.centre().x + 6, box.y + 80, box.w / 2 - 26, 44};
    draw_button(f, keep, "Keep");
    f.spot("Keep", keep, [this] { removing_ = -1; });
    draw_button(f, drop, "Delete");
    f.spot("Yes, delete", drop, [this] {
        events_.erase(events_.begin() + removing_);
        removing_ = -1;
        if (changed) changed();
    });
}
bool Calendar::card(Frame& f, Rect area) {
    f.fill(area, kPanel);
    float y = area.y + 34;
    const auto next = upcoming(today(), 2);
    for (const Event& e : next) {
        f.paragraph(e.title, area.x + 16, y, area.w - 32, 1, 20, {20, Weight::semibold, kWhite});
        f.text(day_of(e.date) + ", " + clock_of(e.minute), area.x + 16, y + 24, {16, Weight::regular, kGrey});
        y += 58;
    }
    if (next.empty()) f.text("Nothing coming up", area.x + 16, y, {17, Weight::regular, kWhite});
    return true;
}
} // namespace parama::apps
