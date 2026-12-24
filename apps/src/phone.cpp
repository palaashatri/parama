#include <algorithm>
#include "parama/apps/comms.hpp"
#include "parama/apps/media.hpp" // minutes()
namespace parama::apps {
using namespace ui;
using policy::Permission;
namespace {
constexpr Color kWhite = rgb(0xffffff), kGrey = rgb(0xa9a9b2), kPanel = rgb(0x1C1C21), kStop = rgb(0xB3261E);
constexpr std::string_view kKeys = "123456789*0#";
bool dials(char c) { return (c >= '0' && c <= '9') || c == '*' || c == '#' || c == '+' || c == '-'; }
void big_button(Frame& f, Rect r, Color color, std::string_view label) {
    f.fill(r, color);
    f.text_centre(label, r.centre().x, r.centre().y + 7, {19, Weight::semibold, kWhite});
}
} // namespace
std::string Phone::who(std::string_view number) const {
    if (may_name())
        for (const Contact& c : contacts_) if (c.number == number) return c.name;
    return std::string(number);
}
void Phone::record(std::string number, Kind kind, std::string time) {
    if (number.size() > kMaxNumber) number.resize(kMaxNumber);
    log_.insert(log_.begin(), Entry{std::move(number), kind, std::move(time)});
    if (log_.size() > kMaxLog) log_.resize(kMaxLog);
    if (kind == Kind::missed && unseen_ < static_cast<int>(kMaxLog)) {
        ++unseen_;
        if (changed) changed();
    }
}
void Phone::type(std::string_view text) {
    for (const char c : text) if (dials(c) && dialled_.size() < kMaxNumber) dialled_ += c;
}
void Phone::backspace() {
    if (!dialled_.empty()) dialled_.pop_back();
}
bool Phone::back() {
    if (page() == 0) return false;
    show_page(0);
    return true;
}
void Phone::call(const std::string& number) {
    if (!line_ || !line_->dial(number)) return;
    dialled_.clear();
    tick(0);
}
// Watches the line, so a call is written down however it ends.
void Phone::tick(float seconds) {
    if (!line_) return;
    const Line::Call now = line_->call();
    if (now != state_) {
        const bool began = state_ == Line::Call::none;
        if (began) {
            other_ = std::string(line_->other()).substr(0, kMaxNumber);
            lasted_ = 0;
            answered_ = false;
            incoming_ = now == Line::Call::ringing;
            declined_ = false;
        }
        if (now == Line::Call::connected) answered_ = true;
        state_ = now;
        if (now == Line::Call::none) {
            const Kind kind = !incoming_ ? Kind::out : answered_ || declined_ ? Kind::in : Kind::missed;
            record(other_, kind, device().clock);
            if (kind == Kind::missed && missed) missed(who(other_));
        }
        if (began && incoming_ && ring) ring();
    }
    if (state_ == Line::Call::connected) lasted_ += seconds;
}
float Phone::next_change() const {
    return line_ && line_->call() != Line::Call::none ? 0.5f : std::numeric_limits<float>::infinity();
}
// The call belongs to the line: losing the screen does not end it.
void Phone::crashed() {
    dialled_.clear();
    show_page(0);
    scroll_to_top();
}
std::vector<std::string> Phone::contents() const {
    std::vector<std::string> names;
    if (may_name()) for (const Contact& c : contacts_) names.push_back(c.name);
    return names;
}
void Phone::show(std::string_view name) {
    for (const Contact& c : contacts_)
        if (c.name == name) { dialled_ = c.number.substr(0, kMaxNumber); show_page(0); }
}
void Phone::call_screen(Frame& f, Rect area) {
    f.fill(area, rgb(0x000000));
    const Line::Call now = line_->call();
    const std::string name = who(line_->other());
    f.paragraph(name, area.x + 20, area.y + 64, area.w - 40, 1, 40, {40, Weight::thin, kWhite});
    const std::string status = now == Line::Call::calling ? "Calling…" : now == Line::Call::ringing ? "Ringing" : "On call " + minutes(lasted_);
    f.text(status, area.x + 20, area.y + 98, {19, Weight::regular, kGrey});
    float y = area.y + 126;
    for (const std::string& part : f.wrap(line_->warning(), area.w - 40, 3, {15, Weight::regular, kGrey})) {
        f.text(part, area.x + 20, y, {15, Weight::regular, kGrey});
        y += 20;
    }
    const Rect bottom{area.x + 20, area.bottom() - 74, area.w - 40, 56};
    if (now == Line::Call::ringing) {
        const Rect no{bottom.x, bottom.y, bottom.w / 2 - 6, bottom.h}, yes{bottom.centre().x + 6, bottom.y, bottom.w / 2 - 6, bottom.h};
        big_button(f, no, kStop, "Decline");
        f.spot("Decline", no, [this] { declined_ = true; line_->hang_up(); tick(0); });
        big_button(f, yes, f.device().accent, "Answer");
        f.spot("Answer", yes, [this] { line_->answer(); tick(0); });
    } else {
        big_button(f, bottom, kStop, "End call");
        f.spot("End call", bottom, [this] { line_->hang_up(); tick(0); });
    }
}
void Phone::dial_pad(Frame& f, Rect area) {
    f.text_centre(dialled_, area.centre().x, area.y + 30, {34, Weight::light, kWhite});
    const float top = area.y + 40, h = std::clamp((area.bottom() - 6 - top) / 5, 20.0f, 66.0f);
    const float w = std::min(110.0f, (area.w - 40) / 3), left = area.centre().x - 1.5f * w;
    for (std::size_t i = 0; i < kKeys.size(); ++i) {
        const Rect r{left + static_cast<float>(i % 3) * w + 3, top + static_cast<float>(i / 3) * h + 2, w - 6, h - 4};
        const std::string key(1, kKeys[i]);
        f.fill(r, kPanel);
        f.text_centre(key, r.centre().x, r.centre().y + 9, {std::min(28.0f, h * 0.55f), Weight::light, kWhite});
        f.spot("Key " + key, r, [this, key] { type(key); });
    }
    const Rect go{left + w + 3, top + 4 * h + 2, w - 6, h - 4}, erase{left + 2 * w + 3, top + 4 * h + 2, w - 6, h - 4};
    f.fill(go, f.device().accent);
    f.icon(Icon::phone, {go.centre().x - 12, go.centre().y - 12, 24, 24}, kWhite);
    f.spot("Call", go, [this] { if (!dialled_.empty()) call(dialled_); });
    f.icon(Icon::erase, {erase.centre().x - 14, erase.centre().y - 14, 28, 28}, kWhite);
    f.spot("Delete digit", erase, [this] { backspace(); });
}
void Phone::build(Frame& f, Rect area) {
    if (line_ && line_->call() != Line::Call::none) return call_screen(f, area);
    header(f, area, "Phone", {"Dial", "Recent", "Contacts"});
    const TextStyle small{15, Weight::regular, kGrey};
    const std::string warning(line_ ? line_->warning() : "No phone line. Calls, including emergency calls, cannot be made.");
    float y = area.y + 96;
    for (const std::string& part : f.wrap(warning, area.w - 40, 3, small)) {
        f.text(part, area.x + 20, y + 14, small);
        y += 20;
    }
    f.spot(warning, {area.x + 20, area.y + 96, area.w - 40, y - area.y - 96});
    const Rect rest{area.x, y + 6, area.w, area.bottom() - y - 6};
    const float scale = f.device().text_scale, row = 62 * scale;
    if (page() == 0) {
        if (line_) dial_pad(f, rest);
    } else if (page() == 1) {
        if (f.drawing() && unseen_ > 0) {
            unseen_ = 0;
            if (changed) changed();
        }
        Frame body = scrolled(f, rest, 8 + row * static_cast<float>(log_.size()));
        float at = rest.y + 4;
        for (const Entry& e : log_) {
            const std::string name = who(e.number), kind = e.kind == Kind::out ? "outgoing" : e.kind == Kind::in ? "incoming" : "missed";
            body.paragraph(name, area.x + 20, at + 26 * scale, area.w - 40, 1, 20, {22, e.kind == Kind::missed ? Weight::semibold : Weight::light, kWhite});
            body.text(kind + " · " + e.time, area.x + 20, at + 47 * scale, small);
            body.spot(name + ", " + kind, {area.x, at, area.w, row - 4}, [this, number = e.number] { call(number); });
            at += row;
        }
        if (log_.empty()) body.text("No calls yet", area.x + 20, rest.y + 30, {20, Weight::light, kGrey});
    } else if (!may_name()) {
        const std::string off = "Contacts are off for this app. Turn them on in Settings › What apps can use.";
        float at = rest.y + 26;
        for (const std::string& part : f.wrap(off, area.w - 40, 4, {17, Weight::regular, kWhite})) {
            f.text(part, area.x + 20, at, {17, Weight::regular, kWhite});
            at += 24;
        }
        f.spot(off, {area.x + 20, rest.y + 8, area.w - 40, at - rest.y - 8});
    } else {
        if (f.drawing()) policy_.open(app_, Permission::contacts, device().clock);
        Frame body = scrolled(f, rest, 8 + row * static_cast<float>(contacts_.size()));
        float at = rest.y + 4;
        for (const Contact& c : contacts_) {
            const Rect badge{area.x + 20, at + 4, 44, 44};
            body.fill(badge, f.device().accent);
            body.text_centre(c.name.substr(0, 1), badge.centre().x, badge.y + 30, {22, Weight::regular, kWhite});
            body.paragraph(c.name, area.x + 78, at + 24 * scale, area.w - 98, 1, 20, {22, Weight::light, kWhite});
            body.text(c.number, area.x + 78, at + 45 * scale, small);
            if (line_) body.spot(c.name, {area.x, at, area.w, row - 4}, [this, number = c.number] { call(number); });
            at += row;
        }
    }
}
bool Phone::card(Frame& f, Rect area) {
    f.fill(area, kPanel);
    const bool busy = line_ && line_->call() != Line::Call::none;
    const std::string title = busy ? who(line_->other()) : log_.empty() ? std::string() : who(log_.front().number);
    f.paragraph(title, area.x + 16, area.y + 39, area.w - 32, 1, 30, {26, Weight::light, kWhite});
    f.text(busy ? "On the line" : log_.empty() ? "No calls yet" : "Last call " + log_.front().time, area.x + 16, area.y + 66, {16, Weight::regular, kGrey});
    return true;
}
} // namespace parama::apps
