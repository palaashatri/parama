#include <algorithm>
#include "parama/apps/comms.hpp"
namespace parama::apps {
using namespace ui;
using policy::Permission;
namespace {
constexpr Color kWhite = rgb(0xffffff), kGrey = rgb(0xa9a9b2), kPanel = rgb(0x1C1C21), kPlain = rgb(0x2A2A31);
constexpr std::size_t kMaxNumber = 20;
constexpr float kUnseen = 1; // seconds off the screen before a message counts as not seen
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
bool dials(char c) { return (c >= '0' && c <= '9') || c == '*' || c == '#' || c == '+' || c == '-'; }
} // namespace
std::string Messages::who(std::string_view number) const {
    if (may_name())
        for (const Contact& c : contacts_) if (c.number == number) return c.name;
    return std::string(number);
}
Messages::Thread* Messages::find(std::string_view number) {
    const auto it = std::ranges::find(threads_, number, &Thread::number);
    return it == threads_.end() ? nullptr : &*it;
}
const Messages::Thread* Messages::find(std::string_view number) const {
    const auto it = std::ranges::find(threads_, number, &Thread::number);
    return it == threads_.end() ? nullptr : &*it;
}
void Messages::add(const std::string& number, std::string body, bool mine, std::string time, bool unread) {
    const std::string from = number.substr(0, kMaxNumber);
    std::string text;
    append(text, body, kMaxText);
    if (from.empty() || text.empty()) return;
    if (!find(from)) {
        if (threads_.size() >= kMaxThreads) threads_.pop_back(); // the quietest goes
        threads_.insert(threads_.begin(), Thread{from, {}, {}, 0});
    }
    Thread& t = *find(from);
    t.messages.push_back({std::move(text), std::move(time), mine, {}, 0});
    if (t.messages.size() > kMaxMessages) t.messages.erase(t.messages.begin());
    if (unread && t.unread < 999) ++t.unread;
    const auto it = threads_.begin() + (&t - threads_.data());
    std::rotate(threads_.begin(), it, it + 1);
    if (screen_ == Screen::thread && open_ == from) scroll_to_end();
    if (changed) changed();
}
std::vector<Messages::Latest> Messages::latest(std::size_t most) const {
    std::vector<Latest> all;
    for (const Thread& t : threads_)
        if (all.size() < most && !t.messages.empty()) all.push_back({who(t.number), t.messages.back().body});
    return all;
}
int Messages::unread() const {
    int all = 0;
    for (const Thread& t : threads_) all += t.unread;
    return all;
}
std::size_t Messages::messages(std::string_view number) const {
    const Thread* t = find(number);
    return t ? t->messages.size() : 0;
}
const std::string& Messages::draft() const {
    static const std::string none;
    const Thread* t = find(open_);
    return t && screen_ == Screen::thread ? t->draft : none;
}
void Messages::open(const std::string& number) {
    open_ = number.substr(0, kMaxNumber);
    if (open_.empty()) return;
    if (!find(open_)) {
        if (threads_.size() >= kMaxThreads) threads_.pop_back();
        threads_.push_back(Thread{open_, {}, {}, 0});
    }
    Thread& t = *find(open_);
    screen_ = Screen::thread;
    typing_ = false;
    note_.clear();
    scroll_to_end();
    if (t.unread > 0) {
        t.unread = 0;
        if (changed) changed();
    }
}
void Messages::send() {
    Thread* t = find(open_);
    if (!t || !line_ || t->draft.empty()) return;
    if (!line_->send({t->number, t->draft})) { note_ = "Not sent"; return; }
    const std::string body = std::move(t->draft), number = t->number;
    t->draft.clear();
    note_.clear();
    add(number, body, true, device().clock);
}
void Messages::type(std::string_view text) {
    if (screen_ == Screen::fresh) {
        if (text == "\n") { if (!number_.empty()) open(number_); return; }
        for (const char c : text) if (dials(c) && number_.size() < kMaxNumber) number_ += c;
    } else if (screen_ == Screen::thread && line_) {
        if (text == "\n") return send();
        if (Thread* t = find(open_)) append(t->draft, text, kMaxText);
    }
}
void Messages::backspace() {
    if (screen_ == Screen::fresh && !number_.empty()) number_.pop_back();
    else if (screen_ == Screen::thread)
        if (Thread* t = find(open_); t && !t->draft.empty()) trim_last(t->draft);
}
bool Messages::back() {
    if (typing_) { typing_ = false; return true; }
    if (screen_ == Screen::list) return false;
    // A conversation nothing was said or written in is not kept.
    std::erase_if(threads_, [](const Thread& t) { return t.messages.empty() && t.draft.empty(); });
    screen_ = Screen::list;
    scroll_to_top();
    return true;
}
void Messages::tick(float seconds) {
    unseen_ = std::min(unseen_ + seconds, 100.0f);
    if (!line_) return;
    while (const auto text = line_->receive()) {
        const std::string from = text->number.substr(0, kMaxNumber);
        const bool watching = screen_ == Screen::thread && open_ == from && unseen_ < kUnseen;
        add(from, text->body, false, device().clock, !watching);
        if (!watching && arrived) arrived(who(from), text->body);
    }
}
// What was typed is kept; only the place on screen is lost.
void Messages::crashed() {
    typing_ = false;
    screen_ = Screen::list;
    scroll_to_top();
}
std::vector<std::string> Messages::contents() const {
    std::vector<std::string> names;
    for (const Thread& t : threads_) if (!t.messages.empty()) names.push_back(who(t.number));
    return names;
}
void Messages::show(std::string_view name) {
    for (const Thread& t : threads_)
        if (who(t.number) == name) { open(t.number); return; }
}
void Messages::list(Frame& f, Rect area) {
    header(f, area, "Messages", {});
    const float scale = f.device().text_scale, row = 66 * scale;
    const Rect view{area.x, area.y + 40, area.w, area.h - 40 - (line_ ? kCommands : 0)};
    Frame body = scrolled(f, view, 30 + row * static_cast<float>(threads_.size()));
    float y = view.y + 6;
    const TextStyle small{15, Weight::regular, kGrey};
    bool any = false;
    for (const Thread& t : threads_) {
        if (t.messages.empty()) continue;
        any = true;
        const std::string name = who(t.number);
        if (y < view.bottom() + 100) {
            const Rect badge{area.x + 20, y + 6, 44, 44};
            body.fill(badge, f.device().accent);
            body.icon(Icon::messages, badge.inset(10), kWhite);
            body.paragraph(name, area.x + 78, y + 26 * scale, area.w - 160, 1, 20, {22, t.unread ? Weight::semibold : Weight::light, kWhite});
            body.text_right(t.messages.back().time, area.right() - 20, y + 24 * scale, small);
            body.paragraph(t.messages.back().body, area.x + 78, y + 48 * scale, area.w - 98, 1, 20, {16, Weight::regular, t.unread ? kWhite : kGrey});
        }
        body.spot(t.unread ? name + ", " + std::to_string(t.unread) + " new" : name, {area.x, y, area.w, row - 4}, [this, number = t.number] { open(number); });
        y += row;
    }
    if (!any) body.text("No messages", area.x + 20, view.y + 30, {20, Weight::light, kGrey});
    if (line_) commands(f, area, {{Icon::plus, "New message", [this] { screen_ = Screen::fresh; number_.clear(); typing_ = false; scroll_to_top(); }}});
}
void Messages::conversation(Frame& f, Rect area) {
    Thread* t = find(open_);
    if (!t) { screen_ = Screen::list; return list(f, area); }
    if (f.drawing() && t->unread > 0) {
        t->unread = 0;
        if (changed) changed();
    }
    const float scale = f.device().text_scale;
    f.paragraph(who(t->number), area.x + 20, area.y + 30, area.w - 40, 1, 30, {26, Weight::light, kWhite});
    const std::string under(line_ ? line_->warning() : "No phone line: messages cannot be sent.");
    // In full, over as many lines as it needs: it says who can and cannot be reached.
    float below = area.y + 52;
    for (const std::string& part : f.wrap(under, area.w - 40, 3, {14, Weight::regular, kGrey})) {
        f.text(part, area.x + 20, below, {14, Weight::regular, kGrey});
        below += 18 * f.device().text_scale;
    }
    f.spot(under, {area.x + 20, area.y + 38, area.w - 40, below - area.y - 48});
    const float keys = typing_ ? Keyboard::kHeight : 0, field_y = area.bottom() - keys - (line_ ? 52 : 0);
    const Rect view{area.x, below - 6, area.w, std::max(0.0f, field_y - below + 2)};
    // Wrapping is kept, so a long conversation does not cost it every frame.
    const float wide = area.w * 0.74f - 24, line = 23 * scale;
    const TextStyle words{17, Weight::regular, kWhite};
    float height = 8;
    for (Message& m : t->messages) {
        if (m.lines.empty() || m.wrapped != wide * scale) {
            m.lines = f.wrap(m.body, wide, 30, words);
            m.wrapped = wide * scale;
        }
        height += static_cast<float>(m.lines.size()) * line + 34 * scale;
    }
    Frame body = scrolled(f, view, height);
    float y = view.y + 4;
    for (const Message& m : t->messages) {
        const float high = static_cast<float>(m.lines.size()) * line + 12;
        if (y + high + 400 > view.y && y < view.bottom() + 800) {
            float widest = 40;
            for (const std::string& part : m.lines) widest = std::max(widest, body.width(part, words));
            const Rect bubble{m.mine ? area.right() - 20 - widest - 24 : area.x + 20, y, widest + 24, high};
            body.fill(bubble, m.mine ? f.device().accent : kPlain);
            float at = y + 6 + 16 * scale;
            for (const std::string& part : m.lines) { body.text(part, bubble.x + 12, at, words); at += line; }
            const TextStyle time{13, Weight::regular, kGrey};
            if (m.mine) body.text_right(m.time, bubble.right(), bubble.bottom() + 15 * scale, time);
            else body.text(m.time, bubble.x, bubble.bottom() + 15 * scale, time);
        }
        y += static_cast<float>(m.lines.size()) * line + 34 * scale;
    }
    if (!note_.empty()) f.text_right(note_, area.right() - 20, area.y + 30, {15, Weight::regular, kWhite});
    if (!line_) return;
    const Rect field{area.x + 12, field_y + 6, area.w - 92, 40}, go{area.right() - 72, field_y + 6, 60, 40};
    f.outline(field, 2, kWhite);
    // The end of what is written stays in sight.
    std::string_view shown = t->draft;
    while (!shown.empty() && f.width(shown, words) > field.w - 20) {
        shown.remove_prefix(1);
        while (!shown.empty() && (static_cast<unsigned char>(shown.front()) & 0xc0) == 0x80) shown.remove_prefix(1);
    }
    const float end = f.text(shown, field.x + 10, field.y + 26, words);
    if (typing_) f.fill({end + 2, field.y + 10, 2, 20}, f.device().accent);
    f.spot("Message field", field, [this] { typing_ = true; scroll_to_end(); });
    f.fill(go, f.device().accent);
    f.icon(Icon::send, {go.centre().x - 11, go.centre().y - 11, 22, 22}, kWhite);
    f.spot("Send", go, [this] { send(); });
    if (typing_) keyboard_.build(f, {area.x, area.bottom() - Keyboard::kHeight, area.w, Keyboard::kHeight}, [this](std::string_view text) { type(text); }, [this] { backspace(); });
}
void Messages::fresh(Frame& f, Rect area) {
    header(f, area, "Messages", {});
    f.text("New message", area.x + 20, area.y + 56, {26, Weight::light, kWhite});
    const Rect field{area.x + 20, area.y + 70, area.w - 180, 40}, go{area.right() - 150, area.y + 70, 130, 40};
    f.outline(field, 2, kWhite);
    if (number_.empty()) f.text("Number", field.x + 10, field.y + 26, {17, Weight::regular, kGrey});
    else f.text(number_, field.x + 10, field.y + 26, {17, Weight::regular, kWhite});
    f.spot("Number field", field, [this] { typing_ = true; });
    draw_button(f, go, "Start writing");
    f.spot("Start writing", go, [this] { if (!number_.empty()) open(number_); });
    const float bottom = area.bottom() - (typing_ ? Keyboard::kHeight : 0);
    const Rect view{area.x, area.y + 122, area.w, std::max(0.0f, bottom - area.y - 122)};
    const float row = 52 * f.device().text_scale;
    if (may_name()) {
        if (f.drawing()) policy_.open(app_, Permission::contacts, device().clock);
        Frame body = scrolled(f, view, 8 + row * static_cast<float>(contacts_.size()));
        float y = view.y + 4;
        for (const Contact& c : contacts_) {
            body.paragraph(c.name, area.x + 20, y + 30, area.w - 160, 1, 20, {22, Weight::light, kWhite});
            body.text_right(c.number, area.right() - 20, y + 29, {15, Weight::regular, kGrey});
            body.spot(c.name, {area.x, y, area.w, row - 4}, [this, number = c.number] { open(number); });
            y += row;
        }
    } else f.paragraph("Contacts are off for this app", area.x + 20, view.y + 26, area.w - 40, 2, 22, {17, Weight::regular, kGrey});
    if (typing_) keyboard_.build(f, {area.x, bottom, area.w, Keyboard::kHeight}, [this](std::string_view text) { type(text); }, [this] { backspace(); });
}
void Messages::build(Frame& f, Rect area) {
    if (f.drawing()) unseen_ = 0;
    if (screen_ == Screen::thread) conversation(f, area);
    else if (screen_ == Screen::fresh) fresh(f, area);
    else list(f, area);
}
bool Messages::card(Frame& f, Rect area) {
    f.fill(area, kPanel);
    float y = area.y + 34;
    for (const Latest& l : latest(2)) {
        f.paragraph(l.who, area.x + 16, y, area.w - 32, 1, 20, {20, Weight::semibold, kWhite});
        f.paragraph(l.body, area.x + 16, y + 24, area.w - 32, 1, 20, {17, Weight::regular, kWhite});
        y += 64;
    }
    return true;
}
} // namespace parama::apps
