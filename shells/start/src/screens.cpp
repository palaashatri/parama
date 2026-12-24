// What the phone's screens look like. Those with controls are laid out once per
// pass, so what is drawn and what can be touched cannot drift apart.
#include <cstdio>
#include "internal.hpp"
namespace parama::start {
using namespace ui;
namespace {
constexpr Color kWhite = rgb(0xffffff), kBlack = rgb(0x000000), kGrey = rgb(0xA9A9B2), kLine = rgb(0x3A3A42), kPanel = rgb(0x1C1C21);
constexpr float kPi = 3.14159265f;
// Turns a flat rectangle in space around a pivot, seen from in front.
Quad turned(Rect r, Vec2 pivot, float around_x, float around_y, Vec2 eye) {
    const Vec2 corners[4] = {{r.x, r.y}, {r.right(), r.y}, {r.right(), r.bottom()}, {r.x, r.bottom()}};
    Quad q;
    for (std::size_t i = 0; i < 4; ++i) {
        const Vec2 d = corners[i] - pivot;
        const float depth = d.x * std::sin(around_y) + d.y * std::sin(around_x);
        const Vec2 p = pivot + Vec2{d.x * std::cos(around_y), d.y * std::cos(around_x)};
        const float k = 1100 / std::max(1100 + depth, 200.0f);
        q[i] = eye + (p - eye) * k;
    }
    return q;
}
Rect scaled(Rect r, float k) { return {r.x + r.w * (1 - k) / 2, r.y + r.h * (1 - k) / 2, r.w * k, r.h * k}; }
} // namespace

// ---------------------------------------------------------------- bars
void Shell::bars(Frame& f) {
    if (Canvas* c = f.canvas()) {
        const Device& d = device();
        c->fill({0, 0, width_, kStatus}, kBlack.with_alpha(d.start_wallpaper ? 0.74f : 1.0f));
        font_.draw(*c, d.clock, 16, 23, {15, Weight::semibold, kWhite});
        const TextStyle s{15, Weight::regular, kWhite};
        const std::string battery = std::to_string(d.battery) + "%";
        float right = width_ - 16 - font_.width(battery, s);
        font_.draw(*c, battery, right, 23, s);
        const char* network = d.flight ? "Flight mode" : d.wifi ? "Wi-Fi" : "";
        font_.draw(*c, network, right - 12 - font_.width(network, s), 23, s);
        c->fill({0, height_ - nav(), width_, nav()}, kBlack);
        const float y = height_ - nav() / 2, third = width_ / 3;
        if (!d.nav_buttons) c->fill({width_ / 2 - 60, y - 2, 120, 4}, kGrey); // where to swipe up from
        else {
        draw_icon(*c, Icon::back, {third / 2 - 12, y - 12, 24, 24}, kWhite, 4);
        c->outline({third * 1.5f - 12, y - 12, 24, 24}, 7, kWhite);
        draw_icon(*c, Icon::list, {third * 2.5f - 12, y - 12, 24, 24}, kWhite, 4);
        }
    }
    const float third = width_ / 3, y = height_ - nav();
    if (device().nav_buttons) {
        f.spot("Back", {0, y, third, nav()});
        f.spot("Start", {third, y, third, nav()});
        f.spot("All apps", {2 * third, y, third, nav()});
    }
    f.spot("Quick settings", {0, 0, width_, kStatus});
}

// ---------------------------------------------------------------- volume
void Shell::volume_screen(Frame& f) {
    if (volume_for_ <= 0) return;
    const Device& d = device();
    const int level = volume_media_ ? d.media_volume : d.ringer;
    const Rect box{14, kStatus + 8, width_ - 28, 62};
    f.fill(box, rgb(0x2A2A31));
    f.text(volume_media_ ? "Media volume" : "Ringer volume", box.x + 14, box.y + 25, {17, Weight::regular, kWhite});
    f.text_right(std::to_string(level), box.right() - 14, box.y + 25, {17, Weight::regular, kWhite});
    const Rect bar{box.x + 14, box.y + 40, box.w - 28, 8};
    f.fill(bar, kLine);
    f.fill({bar.x, bar.y, bar.w * static_cast<float>(level) / 15, bar.h}, d.accent);
}

// ---------------------------------------------------------------- Start
void Shell::draw_start(Canvas& c, float scale) {
    const Vec2 eye{width_ / 2, height_ / 2};
    const float slide = -page_.value * width_ * 0.45f, fade = clamp01(1 - page_.value * 1.25f);
    if (fade <= 0) return;
    const float leave = open_app_ >= 0 ? opened_ : 0;
    const Device& d = device();
    const bool still = d.reduce_motion;
    const int first_row = static_cast<int>(scroll_[0].offset / 93);
    const std::string common = "/" + d.clock + "/" + d.date + "/" + std::to_string(d.accent.r * 65536 + d.accent.g * 256 + d.accent.b) + "/" +
                               std::to_string(static_cast<int>(d.text_scale * 100)) + (d.start_wallpaper ? "w" : "");
    std::vector<int> order;
    for (const Placement& p : grid_.tiles()) if (p.id != selected_) order.push_back(p.id);
    if (selected_ >= 0 && grid_.find(selected_)) order.push_back(selected_); // the held tile is on top
    if (open_app_ >= 0) std::ranges::stable_partition(order, [this](int id) { return id != open_app_; }); // and so is an opening one
    for (const int id : order) {
        const Placement& p = *grid_.find(id);
        const App& a = *app(id);
        Tile& t = *tiles_.at(id);
        Rect r = tile_rect(id).moved(slide, 0);
        const float lift = t.lift.value * edit_.value;
        const float shrink = 1 - 0.07f * edit_.value * (1 - lift) + 0.05f * lift - 0.03f * t.press.value;
        r = scaled(r, shrink);
        if (!still && edit_.value > 0.01f && lift < 0.5f) {
            const float phase = now_ * 1.9f + static_cast<float>(id) * 1.7f;
            r = r.moved(1.6f * std::sin(phase) * edit_.value, 1.8f * std::cos(phase * 0.8f) * edit_.value);
        }
        if (r.bottom() < -60 || r.y > height_ + 60) continue;
        // Turning in after unlocking, and out of the way when an app opens.
        const float delay = std::clamp(static_cast<float>(p.row - first_row) * 0.055f + static_cast<float>(p.column) * 0.028f, 0.0f, 0.55f);
        const float in = ease_out(staggered(entrance_, delay, 0.42f)), out = id == open_app_ ? 0 : ease_in(staggered(leave, delay * 0.45f, 0.42f));
        const float swing = (1 - in) * -1.45f + out * 1.45f;
        const float opacity = fade * clamp01(in * 1.6f) * clamp01((1 - out) * 1.6f);
        if (opacity <= 0.01f) continue;
        const float flip = t.flip < 1 ? ease_in_out(t.flip) * kPi : 0;
        const bool second = flip > kPi / 2;
        Surface& s = second ? t.back : t.front;
        std::string& key = second ? t.back_key : t.front_key;
        const std::size_t face = second ? t.next_face : t.face;
        const int w = std::max(1, static_cast<int>(std::lround(t.w.value * scale))), h = std::max(1, static_cast<int>(std::lround(t.h.value * scale)));
        std::string want = std::to_string(face) + "/" + std::to_string(t.seen) + "/" + std::to_string(static_cast<int>(p.size)) + common;
        const bool sized = s.width() == w && s.height() == h;
        // While turning, the side turning away keeps what it showed.
        if (!sized || (key != want && !(t.flip < 1 && !second))) {
            s.resize(w, h);
            Canvas tile(s, scale);
            draw_face(tile, font_, d, a, face, p.size, {0, 0, static_cast<float>(w) / scale, static_cast<float>(h) / scale});
            key = std::move(want);
        }
        if (t.flip >= 1 && !t.back_key.empty()) { t.back.resize(0, 0); t.back_key.clear(); }
        const float bright = (1 - 0.42f * edit_.value * (1 - lift)) * (1 - 0.45f * std::fabs(std::sin(flip))) * (1 - 0.35f * std::fabs(std::sin(swing)));
        const float ax = t.tilt_x.value + (second ? flip - kPi : flip), ay = t.tilt_y.value;
        const bool flat = std::fabs(ax) < 1e-3f && std::fabs(ay) < 1e-3f && std::fabs(swing) < 1e-3f && std::fabs(shrink - 1) < 1e-3f && bright > 0.995f && t.w.resting() && t.h.resting();
        if (flat) c.image(s, {r.x, r.y}, opacity);
        else if (std::fabs(swing) >= 1e-3f) c.project(s, turned(r, {slide, r.centre().y}, 0, swing, eye), opacity, bright);
        else c.project(s, turned(r, r.centre(), ax, ay, r.centre()), opacity, bright);
        if (id == open_app_) { // the opening tile grows into the app's first screen
            const float grow = ease_in_out(staggered(leave, 0.18f, 0.57f));
            if (grow > 0) {
                const Rect full = mix(r, {0, 0, width_, height_}, grow);
                c.fill(full, mix(a.state == Attention::fresh ? kWhite : d.accent, d.accent, grow));
                const float icon = mix(std::min(r.w, r.h) * 0.4f, 96, grow);
                draw_icon(c, a.icon, {full.centre().x - icon / 2, full.centre().y - icon / 2, icon, icon}, kWhite.with_alpha(clamp01(grow * 3)));
            }
        }
    }
    if (editing() && selected_ >= 0 && gesture_ != Gesture::carry) {
        const float k = clamp01(edit_.value);
        for (const auto& [area, icon] : {std::pair{resize_button(), Icon::resize}, std::pair{unpin_button(), Icon::unpin}}) {
            Path disc;
            disc.circle(area.centre(), 18 * k);
            c.fill(disc, kWhite);
            draw_icon(c, icon, {area.centre().x - 11 * k, area.centre().y - 11 * k, 22 * k, 22 * k}, kBlack, 5);
        }
    }
}

// ---------------------------------------------------------------- all apps
void Shell::list_screen(Frame& f, bool every) {
    const float t = clamp01(page_.value);
    if (t <= 0) return;
    const Device& d = device();
    const bool live = jump_.target == 0;
    f.fill({0, 0, width_, height_}, kBlack.with_alpha((d.start_wallpaper ? 0.80f : 1.0f) * t));
    const float x = (1 - page_.value) * width_;
    const float leave = open_app_ >= 0 && page_.target > 0.5f ? ease_in(staggered(opened_, 0, 0.4f)) : 0;
    const float dim = (1 - 0.92f * clamp01(jump_.value)) * (1 - leave);
    const float bottom = height_ - nav() - (typing_ ? Keyboard::kHeight : 0);
    Frame body = f.clipped({0, kListTop - 10, width_, bottom - kListTop + 10});
    const Color accent = d.accent.with_alpha(dim), ink = kWhite.with_alpha(dim), faint = kGrey.with_alpha(dim);
    int shown = 0;
    for (const Row& row : rows_) {
        const float y = kListTop + row.y - scroll_[1].offset;
        if (!every && (y > bottom || y < kListTop - kRow - 8)) continue;
        Frame& spots = every ? f : body;
        const float trail = (1 - t) * static_cast<float>(std::min(shown++, 12)) * 16 - leave * 60; // later rows follow behind
        const Rect badge{20 + x + trail, y, 44, 44}, whole{badge.x, y, width_ - 40, 46};
        const App* a = row.app >= 0 ? app(row.app) : nullptr;
        if (!a && row.title.empty()) {
            body.outline(badge, 2, accent);
            const std::string letter(1, row.letter);
            body.text_centre(letter, badge.centre().x, y + 29, {24, Weight::regular, ink});
            if (live) spots.spot("Letters, " + letter, whole, [this] { jump_.target = 1; typing_ = false; });
        } else if (!a) {
            body.text(row.title, badge.x, y + 30, {18, Weight::semibold, ink});
            if (live) spots.spot(row.title, whole);
        } else {
            body.fill(badge, accent);
            body.icon(a->icon, badge.inset(9), ink);
            const float left = badge.right() + 14;
            if (!row.title.empty()) { // something inside an app
                body.text(row.title, left, y + 21, {22, Weight::light, ink});
                body.text("In " + a->name, left, y + 41, {15, Weight::light, faint});
                if (live) spots.spot(row.title + ", in " + a->name, whole, [this, id = a->id, thing = row.title] {
                    open(id);
                    if (Page* page = session_->program(id)) page->show(thing);
                });
            } else {
                body.text(a->name, left, y + (a->android ? 21.0f : 30.0f), {24, Weight::light, ink});
                if (a->android) body.text("Android app", left, y + 41, {15, Weight::light, faint});
                if (live) spots.spot(a->name, whole, [this, id = a->id] { open(id); });
            }
        }
    }
    if (rows_.empty()) f.text("Nothing is called “" + search_ + "”", 20 + x, kListTop + 30, {20, Weight::light, kWhite});
    // The heading, the ways to sort, and the field to type in.
    const std::pair<Order, const char*> sorts[] = {{Order::use, "Use"}, {Order::recent, "Recent"}, {Order::name, "Name"}};
    float right = width_ - 20 + x;
    for (const auto& [order, label] : sorts) {
        const bool chosen = order_ == order;
        const TextStyle s{15, chosen ? Weight::semibold : Weight::regular, chosen ? ink : faint};
        const float w = f.width(label, s);
        right -= w;
        f.text(label, right, 56, s);
        if (chosen) f.fill({right, 61, w, 2}, ink);
        std::string name = std::string("Sort by ") + (order == Order::name ? "name" : order == Order::recent ? "recent" : "use");
        if (chosen) name += ", selected";
        if (live) f.spot(std::move(name), {right - 7, 36, w + 14, 30}, [this, order] {
            order_ = order;
            scroll_[1].offset = scroll_[1].velocity = 0;
            rebuild_list();
        });
        right -= 14;
    }
    const TextStyle heading{16, Weight::semibold, ink};
    const std::string_view label = 20 + x + f.width("Find an app, setting or file", heading) < right ? "Find an app, setting or file" : "Find";
    f.text(label, 20 + x, 56, heading);
    const Rect field{20 + x, 67, width_ - 40, 46};
    f.fill(field, kBlack.with_alpha(dim));
    f.outline(field, 2, ink);
    const float end = f.text(search_, field.x + 12, field.y + 30, {19, Weight::regular, ink});
    if (typing_) f.fill({end + 2, field.y + 12, 2, 23}, ink);
    if (live) f.spot("Search field", field, [this] { typing_ = true; rebuild_list(); });
    if (typing_) keyboard_.build(f, {x, bottom, width_, Keyboard::kHeight}, [this](std::string_view text) { type(text); }, [this] { backspace(); });
    if (jump_.value <= 0.01f) return;
    for (int i = 0; i < 26; ++i) {
        const float in = ease_out(staggered(clamp01(jump_.value), static_cast<float>(i / 4) * 0.07f, 0.5f));
        const bool used = std::ranges::any_of(rows_, [i](const Row& r) { return r.app < 0 && r.letter == 'A' + i; });
        const Rect r = letter_rect(i);
        const std::string letter(1, static_cast<char>('A' + i));
        if (!live) f.spot("Jump to " + letter, r);
        if (in <= 0.02f) continue;
        const float half = r.h / 2 * in;
        const Rect box{r.x + x, r.centre().y - half, r.w, 2 * half}; // opening like a shutter
        f.fill(box, used ? d.accent : kPanel);
        Frame inside = f.clipped(box);
        inside.text_centre(letter, r.centre().x + x, r.centre().y + 14, {40, Weight::light, used ? kWhite : rgb(0x77777f)});
    }
}

// ---------------------------------------------------------------- quick panel
void Shell::panel_screen(Frame& whole) {
    Device& d = device();
    Frame f = whole.moved(0, -(1 - clamp01(panel_.value)) * height_);
    f.fill({0, kStatus, width_, height_ - kStatus - nav()}, kBlack);
    struct Toggle { const char* name; const char* second; Icon icon; bool on; std::function<void()> flip; };
    const Toggle toggles[] = {
        {"Wi-Fi", "", Icon::wifi, d.wifi, [this] { Device& own = device(); own.wifi = !own.wifi; if (own.wifi) own.flight = false; }},
        {"Bluetooth", "", Icon::bluetooth, d.bluetooth, [this] { Device& own = device(); own.bluetooth = !own.bluetooth; if (own.bluetooth) own.flight = false; }},
        {"Flight", "mode", Icon::flight, d.flight, [this] { device().set_flight(!device().flight); }},
        {"Rotate", "", Icon::rotate, d.rotate, [this] { device().rotate = !device().rotate; }},
    };
    const float cell = (width_ - 40 - 3 * 10) / 4;
    for (int i = 0; i < 4; ++i) {
        const Toggle& t = toggles[i];
        const Rect r{20 + static_cast<float>(i) * (cell + 10), 46, cell, 84};
        if (t.on) f.fill(r, d.accent);
        f.outline(r, 2, t.on ? d.accent : rgb(0x8C8C96));
        f.icon(t.icon, {r.x + 11, r.y + 11, 24, 24}, kWhite);
        const TextStyle s{15, Weight::regular, kWhite};
        const bool two = *t.second != 0;
        f.text(t.name, r.x + 11, two ? 99 : 116, s);
        if (two) f.text(t.second, r.x + 11, 115.5f, s);
        const std::string name = std::string(t.name) + (two ? std::string(" ") + t.second : "") + (t.on ? ", on" : ", off");
        f.spot(name, r, t.flip);
    }
    f.text("Brightness", 20, 167, {17, Weight::regular, kWhite});
    f.text_right(std::to_string(static_cast<int>(std::lround(d.brightness * 100))) + "%", width_ - 20, 167, {17, Weight::regular, kWhite});
    const Rect bar{20, 184, width_ - 40, 14};
    f.fill(bar, kLine);
    f.fill({bar.x, bar.y, bar.w * d.brightness, bar.h}, kWhite);
    f.spot("Brightness", {bar.x, 170, bar.w, 44}, [this, bar] { device().brightness = clamp01((at_.x - bar.x) / bar.w); });
    f.text("New", 20, 251, {34, Weight::thin, kWhite});
    const TextStyle clear{17, Weight::regular, kWhite};
    f.text_right("Clear all", width_ - 20, 251, clear);
    f.spot("Clear all", {width_ - 30 - f.width("Clear all", clear), 228, f.width("Clear all", clear) + 20, 34}, [this] { session_->clear_notices(); sync(); });
    const Rect view{0, 270, width_, height_ - nav() - 270};
    Frame body = f.clipped(view);
    const float scale = d.text_scale;
    float y = 278 - scroll_[3].offset;
    for (const Notice& n : session_->notices()) {
        const App* a = app(n.app);
        if (!a) continue;
        const TextStyle words{18, Weight::regular, kWhite};
        const auto lines = body.wrap(n.body, width_ - 94, 2, words);
        const float high = (lines.size() > 1 ? 99.0f : 76.0f) * scale;
        body.fill({20, y, width_ - 40, 1}, kLine);
        const Rect badge{20, y + 15, 40, 40};
        body.fill(badge, d.accent);
        body.icon(a->icon, badge.inset(8), kWhite);
        body.text(n.title, 74, y + 32 * scale, {18, Weight::semibold, kWhite});
        body.text_right(n.time, width_ - 20, y + 29 * scale, {15, Weight::regular, kGrey});
        float line = y + 55 * scale;
        for (const auto& text : lines) { body.text(text, 74, line, words); line += 23.5f * scale; }
        body.spot("From " + n.title, {0, y, width_, high}, [this, id = n.app] { open(id); });
        y += high;
    }
    if (session_->notices().empty()) body.text("Nothing new", 20, y + 30, {18, Weight::regular, kGrey});
    scroll_[3].limit = std::max(0.0f, y + scroll_[3].offset + 10 - view.bottom());
}

// ---------------------------------------------------------------- open apps
void Shell::switcher_screen(Frame& whole) {
    const Device& d = device();
    const float in = clamp01(switcher_.value);
    whole.fill({0, kStatus, width_, height_ - kStatus - nav()}, kBlack.with_alpha(in));
    Frame f = whole.moved((1 - in) * width_, 0);
    f.text("Open apps", 20, 93, {58, Weight::thin, kWhite, -1});
    const Rect view{0, 108, width_, height_ - nav() - 108};
    Frame body = f.clipped(view);
    const auto& running = session_->running();
    scroll_[2].limit = std::max(0.0f, static_cast<float>(running.size()) * kEntry + 16 - view.h);
    scroll_[2].offset = std::min(scroll_[2].offset, scroll_[2].resting() ? scroll_[2].limit : scroll_[2].offset);
    float y = 124 - scroll_[2].offset;
    for (std::size_t i = 0; i < running.size(); ++i, y += kEntry) {
        const int id = running[i];
        const App* a = app(id);
        if (!a || y > height_ || y + kEntry < view.y) continue;
        body.icon(a->icon, {20, y, 24, 24}, kWhite);
        body.text(a->name, 56, y + 18, {20, Weight::regular, kWhite});
        const char* state = i == 0 ? "Open" : "Asleep";
        body.text(state, 56 + body.width(a->name, {20, Weight::regular, kWhite}) + 12, y + 18, {16, Weight::regular, kGrey});
        body.icon(Icon::close, {width_ - 52, y + 2, 20, 20}, kWhite);
        const Rect card{20, y + 34, width_ - 40, 172};
        Frame inside = body.clipped(card);
        Page* page = session_->program(id);
        std::vector<Spot> nothing; // a card is a picture, not controls
        Frame picture(inside.canvas(), font_, d, nothing);
        if (!page || !page->card(picture, card)) {
            inside.fill(card, kPanel);
            inside.icon(a->icon, {card.centre().x - 28, card.centre().y - 28, 56, 56}, kWhite);
        }
        body.spot(a->name + (i == 0 ? ", open" : ", asleep"), {20, y, width_ - 40, 206}, [this, id] { open(id); });
        body.spot("Close " + a->name, {width_ - 64, y - 10, 44, 44}, [this, id] {
            if (open_app_ == id) { open_app_ = -1; opening_ = false; opened_ = 0; }
            session_->stop(id);
            sync();
        });
    }
    if (running.empty()) f.text("Nothing is open", 20, 150, {20, Weight::light, kGrey});
}

// ---------------------------------------------------------------- the PIN
void Shell::pin_screen(Frame& f) {
    f.fill({0, 0, width_, height_}, kBlack.with_alpha(0.94f));
    f.text_centre("Enter PIN", width_ / 2, 190, {34, Weight::thin, kWhite});
    if (Canvas* c = f.canvas()) {
        const float left = width_ / 2 - static_cast<float>(pin_.size()) * 13;
        for (std::size_t i = 0; i < pin_.size(); ++i) {
            Path dot;
            dot.circle({left + 13 + static_cast<float>(i) * 26, 240}, 7);
            c->fill(dot, kWhite);
        }
    }
    const double wait = guard_ ? guard_->wait(now_) : 0;
    if (wait > 0) f.text_centre("Too many tries. Wait " + std::to_string(static_cast<int>(std::ceil(wait))) + " s", width_ / 2, 300, {18, Weight::regular, kWhite});
    else if (wrong_pin_) f.text_centre("Wrong PIN", width_ / 2, 300, {18, Weight::regular, kWhite});
    f.text("Cancel", 20, 58, {17, Weight::regular, kWhite});
    f.spot("Cancel", {10, 34, 80, 40}, [this] { asking_pin_ = false; });
    const float w = (width_ - 16) / 3, h = 88, top = height_ - 4 * h - 3 * 4 - 40;
    for (int i = 0; i < 12; ++i) {
        const Rect r{4 + static_cast<float>(i % 3) * (w + 4), top + static_cast<float>(i / 3) * (h + 4), w, h};
        std::string shown, name;
        std::function<void()> press;
        if (i == 9) { name = "Delete digit"; press = [this] { backspace(); }; }
        else if (i == 11) { shown = "Unlock"; name = "Unlock"; press = [this] { attempt_pin(); }; }
        else {
            const std::size_t at = i < 9 ? static_cast<std::size_t>(i) : 9;
            if (at >= keys_.size()) continue;
            shown = std::string(1, keys_[at]);
            name = "Digit " + shown;
            press = [this, digit = shown] { type(digit); };
        }
        f.fill(r, i == 11 ? device().accent : i == 9 ? rgb(0x2A2A31) : kPanel);
        if (i == 9) f.icon(Icon::erase, {r.centre().x - 16, r.centre().y - 16, 32, 32}, kWhite);
        else f.text_centre(shown, r.centre().x, r.centre().y + (i == 11 ? 7.0f : 11.0f), {i == 11 ? 20.0f : 32.0f, Weight::light, kWhite});
        f.spot(std::move(name), r, std::move(press));
    }
}

// ---------------------------------------------------------------- an app
void Shell::draw_app(Canvas& c, float scale) {
    if (open_app_ < 0 || opened_ <= 0 || !app(open_app_)) return;
    const App& a = *app(open_app_);
    if (page_.target > 0.5f || !grid_.find(open_app_) || switcher_.value > 0) { // not opened from a tile
        const float grow = ease_out(staggered(opened_, 0.15f, 0.55f));
        const Rect full{width_ * (1 - grow), 0, width_, height_};
        c.fill(full, device().accent);
        draw_icon(c, a.icon, {full.centre().x - 48, full.centre().y - 48, 96, 96}, kWhite);
    }
    const float t = ease_out(staggered(opened_, 0.72f, 0.28f));
    if (t <= 0) return;
    auto contents = [&](Canvas& into) {
        into.fill({0, 0, width_, height_}, kBlack);
        if (Page* page = session_->program(open_app_)) { page->draw(into, page_area()); return; }
        font_.draw(into, a.name, 20, kStatus + 22, {16 * device().text_scale, Weight::semibold, kWhite});
        font_.draw(into, a.name, 20, kStatus + 76, {58 * device().text_scale, Weight::thin, kWhite, -1});
        const TextStyle s{19 * device().text_scale, Weight::regular, kGrey};
        float y = kStatus + 126;
        for (const auto& line : font_.wrap("This app is not built yet.", width_ - 40, 4, s)) { font_.draw(into, line, 20, y, s); y += 26; }
    };
    if (t >= 1) { contents(c); return; }
    const int w = static_cast<int>(std::lround(width_ * scale)), h = static_cast<int>(std::lround(height_ * scale));
    if (app_shot_.width() != w || app_shot_.height() != h) app_shot_.resize(w, h);
    Canvas into(app_shot_, scale);
    contents(into);
    c.image(app_shot_, {(1 - t) * 70, 0}, t);
}

// ---------------------------------------------------------------- locked
void Shell::draw_lock(Canvas& c) {
    if (unlock_.value >= 0.999f) return;
    const Device& d = device();
    const float up = unlock_.value * height_;
    c.image(wallpaper_, {0, -up});
    Canvas text = c.moved(0, -up - unlock_.value * 60); // the text leaves a little faster
    if (d.wallpaper != static_cast<int>(Scene::picture)) { // a live sky can be bright
        text.gradient({0, height_ * 0.45f, width_, height_ * 0.3f}, kBlack.with_alpha(0), kBlack.with_alpha(0.62f));
        text.fill({0, height_ * 0.75f, width_, height_ * 0.32f}, kBlack.with_alpha(0.62f));
    }
    const float scale = d.text_scale;
    font_.draw(text, d.clock, 24, height_ - 258, {132, Weight::thin, kWhite, -5});
    font_.draw(text, d.date, 24, height_ - 198, {30 * scale, Weight::light, kWhite});
    for (const App& a : session_->apps()) {
        if (a.icon != Icon::calendar || a.faces.empty() || a.faces[0].title.empty()) continue;
        const std::string& more = a.faces[0].body;
        font_.draw(text, a.faces[0].title, 24, height_ - 144.5f, {20 * scale, Weight::semibold, kWhite});
        font_.draw(text, more.substr(0, more.find('\n')), 24, height_ - 117.5f, {20 * scale, Weight::regular, kWhite});
        break;
    }
    float x = 24;
    for (const App& a : session_->apps()) {
        if (a.count <= 0 || x > width_ - 150) continue;
        draw_icon(text, a.icon, {x, height_ - 82, 26, 26}, kWhite);
        x = font_.draw(text, std::to_string(a.count), x + 34, height_ - 63, {22 * scale, Weight::regular, kWhite}) + 23;
    }
    const float hint = d.reduce_motion ? 0 : 3 * std::sin(now_ * 2.4f);
    const TextStyle s{17, Weight::regular, kWhite};
    const float left = width_ - 24 - font_.width("Swipe up", s);
    font_.draw(text, "Swipe up", left, height_ - 65 + hint, s);
    draw_icon(text, Icon::chevron_up, {left - 32, height_ - 82 + hint, 22, 22}, kWhite, 4);
}

// ---------------------------------------------------------------- all of it
void Shell::draw_wallpaper_cache(int w, int h, float scale) {
    const Device& d = session_->device;
    const auto scene = static_cast<Scene>(std::clamp(d.wallpaper, 0, kScenes - 1));
    const bool picture = scene == Scene::picture, still = d.reduce_motion || battery_saver_;
    // The wallpaper moves behind a scroll in whole screen pixels: a smaller move
    // would cost a repaint that looks the same.
    const auto whole = [scale](float v) { return std::round(v * scale) / scale; };
    const WallpaperState s{scene, d.hour, d.reduce_motion ? 5.0f : battery_saver_ ? still_time_ : now_, whole(page_.value * 90), whole(-scroll_[0].offset * 0.12f)};
    const float key = picture ? 0 : s.shift * 7 + s.rise + s.hour * 1000 + static_cast<float>(d.wallpaper);
    const bool sized = wallpaper_.width() == w && wallpaper_.height() == h;
    if (sized && key == wallpaper_key_ && (picture || still || now_ - wallpaper_time_ < 1.0f / 20 * 0.98f) && scene_fade_ >= 1) return;
    if (!sized) wallpaper_.resize(w, h);
    Canvas paint(wallpaper_, scale);
    draw_wallpaper(paint, {0, 0, width_, height_}, s);
    if (scene_fade_ < 1 && old_wallpaper_.width() == w && old_wallpaper_.height() == h) paint.image(old_wallpaper_, {0, 0}, 1 - ease_in_out(scene_fade_));
    wallpaper_key_ = key;
    wallpaper_time_ = now_;
}
void Shell::draw(Surface& target, float scale) {
    sync();
    const int w = static_cast<int>(std::lround(width_ * scale)), h = static_cast<int>(std::lround(height_ * scale));
    if (target.width() != w || target.height() != h) target.resize(w, h);
    Canvas c(target, scale);
    if (!screen_on_) { c.fill({0, 0, width_, height_}, kBlack); return; }
    std::vector<Spot> spots;
    Frame f(&c, font_, device(), spots);
    const bool wallpaper = wallpaper_visible();
    if (wallpaper) draw_wallpaper_cache(w, h, scale);
    if (unlock_.value > 0) {
        if (device().start_wallpaper && wallpaper) {
            c.image(wallpaper_, {0, 0});
            c.fill({0, 0, width_, height_}, kBlack.with_alpha(0.12f + 0.35f * clamp01(edit_.value)));
        } else c.fill({0, 0, width_, height_}, kBlack);
        const bool covered = (open_app_ >= 0 && opened_ >= 1) || switcher_.value >= 0.999f || panel_.value >= 0.999f;
        if (!covered) {
            draw_start(c, scale);
            list_screen(f);
        }
        if (panel_.value < 0.999f) {
            if (switcher_.value < 0.999f) draw_app(c, scale);
            if (switcher_.value > 0.001f) switcher_screen(f);
        }
        if (panel_.value > 0.001f) panel_screen(f);
        bars(f);
    }
    draw_lock(c);
    if (asking_pin_) pin_screen(f);
    volume_screen(f);
    if (gesture_ == Gesture::back) { // an arrow comes in with the finger
        const float travel = std::clamp((at_.x - start_.x) * static_cast<float>(edge_), 0.0f, kSwipe);
        const float x = edge_ > 0 ? travel - 48 : width_ - travel;
        const Rect disc{x, start_.y - 24, 48, 48};
        Path circle;
        circle.circle(disc.centre(), 24);
        c.fill(circle, travel >= kSwipe ? device().accent : rgb(0x2A2A31));
        draw_icon(c, Icon::back, disc.inset(12), kWhite, 4);
    }
    if (focus_ >= 0) {
        const auto all = ordered();
        if (focus_ < static_cast<int>(all.size())) {
            const Rect r = all[static_cast<std::size_t>(focus_)].area;
            c.outline(r, 3, kWhite);
            c.outline(r.inset(3), 1, kBlack);
        }
    }
}
std::vector<Element> Shell::elements() const {
    // Laying a screen out without drawing it records what can be touched; it
    // changes nothing the caller can see.
    Shell& self = const_cast<Shell&>(*this);
    std::vector<Spot> spots;
    Frame f(nullptr, font_, self.device(), spots);
    std::vector<Element> all;
    const View v = view();
    if (v == View::lock) {
        if (!asking_pin_) return {{"Unlock", {0, 0, width_, height_}}};
        self.pin_screen(f);
    } else {
        if (v == View::start) {
            if (editing() && selected_ >= 0) { all.push_back({"Change size", resize_button()}); all.push_back({"Unpin", unpin_button()}); }
            for (const Placement& p : grid_.tiles()) {
                const App* a = app(p.id);
                if (!a) continue;
                std::string name = a->name;
                if (a->state == Attention::stopped) name += ", stopped";
                else if (a->count > 0) name += ", " + std::to_string(a->count) + " new";
                else if (a->state == Attention::fresh) name += ", new";
                all.push_back({std::move(name), tile_rect(p.id)});
            }
        } else if (v == View::list) self.list_screen(f, true);
        else if (v == View::panel) self.panel_screen(f);
        else if (v == View::switcher) self.switcher_screen(f);
        else if (Page* page = self.session_->program(open_app_)) {
            for (Element& e : page->elements(page_area())) all.push_back(std::move(e));
        }
        self.bars(f);
    }
    for (Spot& s : spots) all.push_back({std::move(s.name), s.area});
    return all;
}
} // namespace parama::start
