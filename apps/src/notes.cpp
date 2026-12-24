#include <algorithm>
#include "parama/apps/apps.hpp"
#include "parama/ui/picture.hpp"
namespace parama::apps {
using namespace ui;
using policy::Permission;
namespace {
constexpr Color kWhite = rgb(0xffffff), kGrey = rgb(0xa9a9b2), kPanel = rgb(0x1C1C21), kPlain = rgb(0x2A2A31);
void trim_last(std::string& s) {
    while (s.size() > 1 && (static_cast<unsigned char>(s.back()) & 0xc0) == 0x80) s.pop_back();
    if (!s.empty()) s.pop_back();
}
// Never cuts a character in half.
void append(std::string& s, std::string_view text, std::size_t limit) {
    std::size_t take = std::min(text.size(), limit - std::min(limit, s.size()));
    while (take > 0 && take < text.size() && (static_cast<unsigned char>(text[take]) & 0xc0) == 0x80) --take;
    s += text.substr(0, take);
}
} // namespace
Notes::Notes(policy::Policy& policy, int app) : policy_(policy), app_(app) {
    notes_ = {{"Things to pack", "Charger, both cables\nBlue folder\nGift for Dad\nMedicines from the top shelf\nAsk Meera about the ", "22:47", {}},
              {"Lab questions", "Why does the second reading drift?", "18:02", {}},
              {"Films to watch", "Four on the list", "Monday", {}},
              {"Rent split", "Three ways, due on the fifth", "1 December", {}}};
}
const std::string& Notes::title() const { return note().title; }
const std::string& Notes::body() const { return note().body; }
const std::string& Notes::saved_at() const { return note().saved; }
void Notes::changed() {
    message_.clear();
    note().saved = device().clock;
}
void Notes::type(std::string_view text) {
    if (listing_ || notes_.empty() || sheet_ != Sheet::none) return;
    if (in_title_) {
        if (text == "\n") { in_title_ = false; return; }
        append(note().title, text, kMaxTitle);
    } else append(note().body, text, kMaxBody);
    changed();
}
void Notes::backspace() {
    if (listing_ || notes_.empty() || sheet_ != Sheet::none) return;
    std::string& s = in_title_ ? note().title : note().body;
    if (s.empty()) return;
    trim_last(s);
    changed();
}
bool Notes::back() {
    if (sheet_ != Sheet::none) sheet_ = Sheet::none;
    else if (listing_) listing_ = false;
    else return false;
    return true;
}
// Every change is saved as it is made, so only what was open on screen is lost.
void Notes::crashed() {
    sheet_ = Sheet::none;
    listing_ = in_title_ = false;
    typing_ = true;
    message_.clear();
    scroll_to_top();
}
std::string Notes::saved_note() const { return "Saved at " + saved_at() + "."; }
std::vector<std::string> Notes::contents() const {
    std::vector<std::string> names;
    for (const Note& n : notes_) names.push_back(n.title.empty() ? "Untitled note" : n.title);
    return names;
}
void Notes::show(std::string_view name) {
    for (std::size_t i = 0; i < notes_.size(); ++i)
        if (notes_[i].title == name) { current_ = i; listing_ = false; sheet_ = Sheet::none; scroll_to_top(); }
}
void Notes::add_note() {
    if (notes_.size() >= kMaxNotes) return;
    notes_.insert(notes_.begin(), Note{"", "", device().clock, {}});
    current_ = 0;
    listing_ = false;
    typing_ = in_title_ = true;
    scroll_to_top();
}
// Title, body with a cursor, then photos. Returns the y below them.
float Notes::text_of_note(Frame& f, Rect area, float y, bool wide) {
    const float scale = f.device().text_scale, x = area.x;
    const Note& n = note();
    const TextStyle title{wide ? 38.0f : 44.0f, wide ? Weight::thin : Weight::light, kWhite, -0.5f};
    const std::string heading = n.title.empty() ? "Title" : n.title;
    TextStyle faint = title;
    if (n.title.empty()) faint.color = kGrey;
    const float title_y = y + 36 * scale;
    f.paragraph(heading, x, title_y, area.w, 1, 48, faint);
    f.spot(n.title.empty() ? "Title" : n.title, {x, y, area.w, 48 * scale}, [this] { in_title_ = true; typing_ = true; });
    const float size = wide ? 19 : 21, leading = (wide ? 29.4f : 31.6f) * scale;
    const TextStyle body{size, Weight::regular, kWhite};
    float line = y + (wide ? 75.0f : 82.0f) * scale;
    std::vector<std::string> lines;
    for (std::size_t from = 0; from <= n.body.size() && lines.size() < 2000;) {
        std::size_t to = n.body.find('\n', from);
        if (to == std::string::npos) to = n.body.size();
        const std::string part = n.body.substr(from, to - from);
        auto wrapped = f.wrap(part, area.w, 200, body);
        if (wrapped.empty()) wrapped.push_back("");
        for (auto& w : wrapped) lines.push_back(std::move(w));
        from = to + 1;
    }
    float end = x;
    const float top = line;
    for (const std::string& text : lines) {
        if (line > area.y - 40 && line < area.bottom() + 800) end = f.text(text, x, line, body);
        else end = x;
        line += leading;
    }
    if (!n.body.empty() && n.body.back() == ' ') end += f.width(" ", body);
    const float at = in_title_ ? title_y : line - leading;
    const float cursor_x = in_title_ ? x + (n.title.empty() ? 0.0f : f.width(n.title, title)) : end;
    f.fill({std::min(cursor_x + 2, x + area.w), at - 18, wide ? 2.0f : 3.0f, 24}, wide ? kWhite : f.device().accent);
    f.spot("Note text", {x, top - leading, area.w, std::max(leading * static_cast<float>(lines.size()) + 20, 60.0f)}, [this] { in_title_ = false; typing_ = true; });
    for (const int photo : n.photos) {
        const Rect frame{x, line - 8, 150, 100};
        if (policy_.may_read(app_, static_cast<std::uint64_t>(photo))) {
            f.picture(frame, photo - 1);
            f.spot("Attached photo", frame);
        } else {
            f.outline(frame, 2, kGrey);
            f.text("Photo access is off", frame.x + 8, frame.y + 55, {14, Weight::regular, kGrey});
            f.spot("Photo access is off", frame);
        }
        line += 110;
    }
    return line;
}
void Notes::sheet(Frame& f, Rect area) {
    struct Choice { std::string label; std::function<void()> run; };
    std::vector<Choice> choices;
    std::string question;
    switch (sheet_) {
    case Sheet::share:
        question = "Share";
        choices = {{"Copy the text", [this] { clipboard_ = note().body; message_ = "Copied"; sheet_ = Sheet::none; }}};
        break;
    case Sheet::remove:
        question = "Delete this note?";
        choices = {{"Keep", [this] { sheet_ = Sheet::none; }},
                   {"Yes, delete", [this] {
                        notes_.erase(notes_.begin() + static_cast<std::ptrdiff_t>(current_));
                        current_ = 0;
                        sheet_ = Sheet::none;
                        listing_ = true;
                        if (notes_.empty()) add_note();
                    }}};
        break;
    case Sheet::more:
        choices = {{"New note", [this] { sheet_ = Sheet::none; add_note(); }},
                   {"Add a photo", [this] { sheet_ = Sheet::photos; }},
                   {"Paste", [this] { sheet_ = Sheet::none; if (!clipboard_.empty()) type(clipboard_); }},
                   {typing_ ? "Hide keyboard" : "Show keyboard", [this] { typing_ = !typing_; sheet_ = Sheet::none; }}};
        break;
    default: return;
    }
    const float row = 48, height = row * static_cast<float>(choices.size()) + (question.empty() ? 8 : 48);
    const Rect box{area.x, area.bottom() - height, std::min(area.w, 390.0f), height};
    f.spot("Close menu", area, [this] { sheet_ = Sheet::none; });
    f.fill(box, kPlain);
    float y = box.y + 4;
    if (!question.empty()) {
        f.text(question, box.x + 20, y + 30, {20, Weight::semibold, kWhite});
        y += 44;
    }
    for (Choice& c : choices) {
        f.text(c.label, box.x + 20, y + 30, {19, Weight::regular, kWhite});
        f.spot(c.label, {box.x, y, box.w, row}, std::move(c.run));
        y += row;
    }
}
void Notes::phone(Frame& f, Rect area) {
    const float bar_top = area.bottom() - kCommands - (typing_ && !listing_ ? Keyboard::kHeight : 0);
    if (listing_) {
        header(f, area, "Notes", {});
        const float scale = f.device().text_scale;
        const Rect view{area.x, area.y + 40, area.w, area.bottom() - kCommands - area.y - 40};
        Frame body = scrolled(f, view, 20 + 62 * scale * static_cast<float>(notes_.size()));
        float y = view.y + 10;
        for (std::size_t i = 0; i < notes_.size(); ++i) {
            const std::string name = notes_[i].title.empty() ? "Untitled note" : notes_[i].title;
            if (y < view.bottom() + 800) {
                body.text(name, area.x + 20, y + 26 * scale, {24, Weight::light, kWhite});
                body.text("Saved " + notes_[i].saved, area.x + 20, y + 47 * scale, {15, Weight::regular, kGrey});
            }
            body.spot(name, {area.x, y, area.w, 56 * scale}, [this, i] { current_ = i; listing_ = false; scroll_to_top(); });
            y += 62 * scale;
        }
        commands(f, area, {{Icon::plus, "New note", [this] { add_note(); }}});
        return;
    }
    header(f, area, "Notes", {});
    f.text_right(message_.empty() ? "Saved " + note().saved : message_, area.right() - 20, area.y + 22, {15, Weight::regular, kGrey});
    const Rect view{area.x, area.y + 30, area.w, bar_top - area.y - 30};
    Frame body = scrolled(f, view, content_);
    const float end = text_of_note(body, {area.x + 20, view.y, area.w - 40, view.h}, view.y + 2, false);
    content_ = end - view.y + 20;
    const Rect bar_area{area.x, area.y, area.w, bar_top + kCommands - area.y};
    commands(f, bar_area, {{Icon::check, "List", [this] { listing_ = true; in_title_ = false; scroll_to_top(); }},
                           {Icon::share, "Share", [this] { sheet_ = Sheet::share; }},
                           {Icon::trash, "Delete", [this] { sheet_ = Sheet::remove; }, "Delete this note"},
                           {Icon::more, "More", [this] { sheet_ = Sheet::more; }}});
    if (typing_) keyboard_.build(f, {area.x, area.bottom() - Keyboard::kHeight, area.w, Keyboard::kHeight}, [this](std::string_view t) { type(t); }, [this] { backspace(); });
}
void Notes::window(Frame& f, Rect area) {
    const float side = 190;
    float y = area.y + 12;
    for (std::size_t i = 0; i < notes_.size() && y + 39 < area.bottom() - 44; ++i) {
        const std::string name = notes_[i].title.empty() ? "Untitled note" : notes_[i].title;
        const Rect item{area.x, y, side, 39};
        if (i == current_) f.fill(item, kPlain);
        f.paragraph(name, area.x + 16, y + 25, side - 24, 1, 20, {18, Weight::regular, kWhite});
        f.spot(name, item, [this, i] { current_ = i; sheet_ = Sheet::none; scroll_to_top(); });
        y += 39;
    }
    const Rect fresh{area.x, area.bottom() - 40, side, 40};
    f.icon(Icon::plus, {fresh.x + 16, fresh.y + 9, 20, 20}, kWhite);
    f.text("New note", fresh.x + 46, fresh.y + 25, {17, Weight::regular, kWhite});
    f.spot("New note", fresh, [this] { add_note(); });
    f.fill({area.x + side, area.y, 1, area.h}, rgb(0x3A3A42));
    const Rect view{area.x + side + 1, area.y, area.w - side - 1, area.h};
    Frame body = scrolled(f, view, content_);
    const float end = text_of_note(body, {view.x + 22, view.y, view.w - 44, view.h}, view.y + 16, true);
    content_ = end - view.y + 20;
}
void Notes::build(Frame& f, Rect area) {
    if (current_ >= notes_.size()) current_ = 0;
    if (area.w >= 560) window(f, area);
    else phone(f, area);
    sheet(f, area);
    if (sheet_ == Sheet::photos) {
        f.spot("Close picker", area, [this] { sheet_ = Sheet::none; });
        f.fill(area, rgb(0x000000));
        f.text("Choose a photo for this note", area.x + 20, area.y + 30, {19, Weight::regular, kWhite});
        const float cell = (std::min(area.w, 390.0f) - 16) / 3, high = std::min(110.0f, (area.h - 60) / 3 - 4);
        for (int i = 0; i < kPictures; ++i) {
            const Rect r{area.x + 4 + static_cast<float>(i % 3) * (cell + 4), area.y + 48 + static_cast<float>(i / 3) * (high + 4), cell, high};
            f.picture(r, i);
            f.spot("Photo " + std::to_string(i + 1), r, [this, id = i + 1] {
                policy_.pick(app_, static_cast<std::uint64_t>(id));
                if (note().photos.size() < 8 && std::ranges::find(note().photos, id) == note().photos.end()) note().photos.push_back(id);
                sheet_ = Sheet::none;
                typing_ = false;
                changed();
            });
        }
    }
}
bool Notes::card(Frame& f, Rect area) {
    f.fill(area, kPanel);
    if (notes_.empty()) return true;
    f.paragraph(note().title, area.x + 16, area.y + 39, area.w - 32, 1, 30, {26, Weight::light, kWhite});
    float y = area.y + 71;
    std::size_t from = 0;
    for (int i = 0; i < 3 && from < note().body.size(); ++i) {
        std::size_t to = note().body.find('\n', from);
        if (to == std::string::npos) to = note().body.size();
        f.paragraph(note().body.substr(from, to - from), area.x + 16, y, area.w - 32, 1, 23, {17, Weight::regular, kWhite});
        y += 23;
        from = to + 1;
    }
    return true;
}
} // namespace parama::apps
