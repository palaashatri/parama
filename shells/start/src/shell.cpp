// State, touches and time. What the screens look like is in screens.cpp and
// face.cpp.
#include <cctype>
#include "internal.hpp"
namespace parama::start {
using namespace ui;
namespace {
constexpr float kHold = 0.45f, kSlop = 9;
constexpr float kWallpaperEvery = 1.0f / 20;
constexpr float kEntrance = 0.75f, kOpen = 0.55f, kTurnEvery = 2.1f, kSameTile = 2;
} // namespace

Shell::Shell(Font& font, std::vector<App> apps, float width, float height)
    : font_(font), own_(std::make_unique<Session>(std::move(apps))), session_(own_.get()), width_(width), height_(height) { start(); }
Shell::Shell(Font& font, Session& session, float width, float height) : font_(font), session_(&session), width_(width), height_(height) { start(); }
Shell::~Shell() = default;
void Shell::start() {
    edit_.stiffness = 420; edit_.damping = 34;
    unlock_.stiffness = 210; unlock_.damping = 27;
    page_.stiffness = 260; page_.damping = 30;
    jump_.stiffness = 300; jump_.damping = 32;
    panel_.stiffness = 300; panel_.damping = 32;
    switcher_.stiffness = 300; switcher_.damping = 32;
    session_->attach(font_);
    session_->locked = true; // it begins on the lock screen
    seen_ = session_->changes();
    rebuild_list();
}

// ---------------------------------------------------------------- the session
void Shell::sync() {
    if (buttons_ != session_->device.nav_buttons) { buttons_ = session_->device.nav_buttons; aim_tiles(); rebuild_list(); }
    if (const int wanted = session_->take_request(); wanted >= 0 && view() != View::lock) open(wanted);
    if (seen_ == session_->changes()) return;
    seen_ = session_->changes();
    std::vector<int> gone;
    for (const Placement& p : grid_.tiles()) if (!app(p.id)) gone.push_back(p.id);
    for (const int id : gone) {
        if (id == selected_) { selected_ = -1; if (gesture_ == Gesture::carry) gesture_ = Gesture::ignored; }
        if (id == pressed_tile_) pressed_tile_ = -1;
        grid_.remove(id);
        carry_origin_.remove(id);
    }
    const auto ended = [this](int id) {
        return !app(id) || app(id)->state == Attention::stopped || std::ranges::find(session_->running(), id) == session_->running().end();
    };
    if (open_app_ >= 0 && opening_ && ended(open_app_)) {
        // It stopped, or was closed from the other shell: it leaves at once.
        opening_ = false;
        opened_ = 0;
        open_app_ = -1;
        if (gesture_ == Gesture::forward) gesture_ = Gesture::ignored;
    }
    if (open_app_ >= 0 && !app(open_app_)) { open_app_ = -1; opened_ = 0; opening_ = false; }
    if (!gone.empty()) aim_tiles();
    // Content that will not turn into place is shown at once.
    for (auto& [id, t] : tiles_) {
        const Placement* p = grid_.find(id);
        const App* a = app(id);
        if (!p || !a || (calm() && !session_->device.reduce_motion && p->size != Size::small && a->state != Attention::stopped)) continue;
        t->seen = session_->revision(id);
        t->face = t->next_face = 0;
        t->flip = 1;
    }
    rebuild_list();
}
void Shell::update(App next) { session_->update(std::move(next)); sync(); }
void Shell::pin(int id, Size size) {
    if (!app(id)) return;
    grid_.add(id, size);
    aim_tiles();
}
void Shell::set_time(float hour, std::string clock, std::string date) {
    Device& d = device();
    if (clock.size() > 8) clock.resize(8);
    if (date.size() > 40) date.resize(40);
    d.hour = hour;
    d.clock = std::move(clock);
    d.date = std::move(date);
}
void Shell::set_reduce_motion(bool on) { device().reduce_motion = on; }
void Shell::set_accent(Color color) { device().accent = color; }
void Shell::set_scene(Scene scene) { device().wallpaper = static_cast<int>(scene); }
void Shell::set_battery_saver(bool on) {
    if (on && !battery_saver_) still_time_ = now_;
    battery_saver_ = on;
}
void Shell::set_screen_on(bool on) {
    if (!on) pointer_cancel();
    screen_on_ = on;
}
void Shell::set_guard(policy::Guard* guard, std::uint32_t seed) {
    guard_ = guard;
    random_.seed(seed);
    asking_pin_ = false;
}

// ---------------------------------------------------------------- layout
Rect Shell::home_rect(const Placement& p) const {
    const float cell = (width_ - 2 * kMargin - (kColumns - 1) * kGap) / kColumns, pitch = cell + kGap;
    const Cells c = cells(p.size);
    return {kMargin + static_cast<float>(p.column) * pitch, kTop + static_cast<float>(p.row) * pitch,
            static_cast<float>(c.w) * pitch - kGap, static_cast<float>(c.h) * pitch - kGap};
}
float Shell::nav() const { return session_->device.nav_buttons ? kNav : kHandle; }
bool Shell::back_swipes() const {
    const View v = view();
    return v == View::app || v == View::panel || v == View::switcher || v == View::list || (v == View::start && editing());
}
Rect Shell::page_area() const { return {0, kStatus, width_, height_ - kStatus - nav()}; }
void Shell::aim_tiles() {
    std::erase_if(tiles_, [this](const auto& t) { return !grid_.find(t.first); });
    for (const Placement& p : grid_.tiles()) {
        auto& t = tiles_[p.id];
        if (!t) t = std::make_unique<Tile>();
        const Rect r = home_rect(p);
        const bool carried = gesture_ == Gesture::carry && p.id == selected_;
        if (!t->placed) {
            t->each([](Spring& s) { s.jump(0); });
            t->x.jump(r.x); t->y.jump(r.y); t->w.jump(r.w); t->h.jump(r.h);
            for (Spring* s : {&t->tilt_x, &t->tilt_y, &t->press}) { s->stiffness = 500; s->damping = 30; }
            t->seen = session_->revision(p.id);
            t->placed = true;
        }
        if (!carried) { t->x.target = r.x; t->y.target = r.y; }
        t->w.target = r.w; t->h.target = r.h;
    }
    const float pitch = (width_ - 2 * kMargin + kGap) / kColumns;
    const float content = kTop + static_cast<float>(grid_.rows()) * pitch + (editing() ? 90.0f : 10.0f);
    scroll_[0].limit = std::max(0.0f, content - (height_ - nav()));
}
void Shell::rebuild_list() {
    rows_.clear();
    float y = 0;
    auto add = [&](Row row) { row.y = y; rows_.push_back(std::move(row)); y += kRow; };
    std::vector<const App*> apps;
    for (const App& a : session_->apps()) apps.push_back(&a);
    if (!search_.empty()) {
        for (Found& found : session_->search(search_)) add({.app = found.app, .title = std::move(found.thing)});
    } else if (order_ == Order::name) {
        char last = 0;
        for (const App* a : apps) {
            const char letter = a->name.empty() || !std::isalpha(static_cast<unsigned char>(a->name[0])) ? '#' : static_cast<char>(std::toupper(static_cast<unsigned char>(a->name[0])));
            if (letter != last) { add({.letter = letter}); last = letter; }
            add({.app = a->id, .letter = letter});
        }
    } else {
        std::vector<const App*> used, unused;
        for (const App* a : apps) (session_->opened_at(a->id) ? used : unused).push_back(a);
        std::ranges::stable_sort(used, [this](const App* a, const App* b) {
            if (order_ == Order::use && session_->uses(a->id) != session_->uses(b->id)) return session_->uses(a->id) > session_->uses(b->id);
            return session_->opened_at(a->id) > session_->opened_at(b->id);
        });
        if (!used.empty()) add({.title = order_ == Order::recent ? "Recent" : "Most used"});
        for (const App* a : used) add({.app = a->id});
        if (!unused.empty()) add({.title = "Not opened yet"});
        for (const App* a : unused) add({.app = a->id});
    }
    const float view = height_ - nav() - (typing_ ? Keyboard::kHeight : 0);
    scroll_[1].limit = std::max(0.0f, kListTop + y + 8 - view);
    scroll_[1].offset = std::min(scroll_[1].offset, scroll_[1].limit);
}
Rect Shell::row_rect(const Row& r) const { return {20, kListTop + r.y - scroll_[1].offset, width_ - 40, 44}; }
Rect Shell::tile_rect(int id) const {
    const auto t = tiles_.find(id);
    return t == tiles_.end() ? Rect{} : t->second->rect().moved(0, -scroll_[0].offset);
}
int Shell::tile_at(Vec2 at) const {
    if (at.y >= height_ - nav() || at.y < kStatus) return -1;
    if (selected_ >= 0 && tile_rect(selected_).contains(at)) return selected_;
    for (const Placement& p : grid_.tiles()) if (tile_rect(p.id).contains(at)) return p.id;
    return -1;
}
int Shell::list_row_at(Vec2 at) const {
    if (at.y < kListTop - 6 || at.y >= height_ - nav() - (typing_ ? Keyboard::kHeight : 0)) return -1;
    const int i = static_cast<int>(std::floor((at.y - kListTop + scroll_[1].offset) / kRow));
    return i >= 0 && i < static_cast<int>(rows_.size()) ? i : -1;
}
// Kept on the screen even when the tile reaches its edge.
Rect Shell::resize_button() const { const Rect r = tile_rect(selected_); return {std::min(r.right() - 26, width_ - 42), r.bottom() - 26, 44, 44}; }
Rect Shell::unpin_button() const { const Rect r = tile_rect(selected_); return {std::min(r.right() - 26, width_ - 42), r.y - 18, 44, 44}; }
Rect Shell::letter_rect(int i) const { return {20 + static_cast<float>(i % 4) * 88.5f, kStatus + 72 + static_cast<float>(i / 4) * 92, 80, 80}; }

// ---------------------------------------------------------------- state
View Shell::view() const {
    if (unlock_.target < 1) return View::lock;
    if (panel_.target > 0.5f) return View::panel;
    if (switcher_.target > 0.5f) return View::switcher;
    if (open_app_ >= 0 && opening_) return View::app;
    return page_.target > 0.5f ? View::list : View::start;
}
Scroller& Shell::scroller() {
    switch (view()) {
    case View::list: return scroll_[1];
    case View::switcher: return scroll_[2];
    case View::panel: return scroll_[3];
    default: return scroll_[0];
    }
}
Page* Shell::showing() { return view() == View::app ? session_->program(open_app_) : nullptr; }
bool Shell::wallpaper_visible() const {
    if (unlock_.value < 0.999f || unlock_.target < 1) return true;
    if (!session_->device.start_wallpaper) return false;
    const bool covered = (open_app_ >= 0 && opened_ >= 1) || (switcher_.value >= 0.999f) || (panel_.value >= 0.999f);
    return !covered;
}
bool Shell::moving() const {
    if (gesture_ != Gesture::none && gesture_ != Gesture::ignored) return true;
    if (!unlock_.resting() || !page_.resting() || !edit_.resting() || !jump_.resting() || !panel_.resting() || !switcher_.resting()) return true;
    for (const Scroller& s : scroll_) if (!s.resting()) return true;
    if (entrance_ < 1 || returning_ || scene_fade_ < 1 || opened_ != (opening_ ? 1.0f : 0.0f)) return true;
    if (!session_->device.reduce_motion && editing()) return true; // tiles float gently while editing
    if (open_app_ >= 0 && opening_) {
        const Page* page = session_->program(open_app_);
        if (page && page->moving()) return true;
    }
    return std::ranges::any_of(tiles_, [](const auto& t) { return !t.second->resting(); });
}
bool Shell::dragged(const Spring& s) const {
    return (gesture_ == Gesture::unlock && &s == &unlock_) || (gesture_ == Gesture::page && &s == &page_) ||
           (gesture_ == Gesture::pull && &s == &panel_) || (gesture_ == Gesture::push && &s == &panel_) || (page_held_ && &s == &page_);
}
// Tiles only turn when someone could be looking and nothing else is going on.
bool Shell::calm() const {
    return screen_on_ && view() == View::start && !editing() && gesture_ == Gesture::none && entrance_ >= 1 && page_.resting() && opened_ <= 0 && unlock_.value >= 1 && panel_.value <= 0 && switcher_.value <= 0;
}
float Shell::next_frame_in() const {
    constexpr float never = std::numeric_limits<float>::infinity();
    const float fed = session_->device.sounding ? 0.05f : never; // sound is kept coming, screen or not
    if (!screen_on_) return fed;
    if (moving()) return 0;
    float soonest = fed;
    if (volume_for_ > 0) soonest = std::min(soonest, volume_for_);
    if (view() == View::app && session_->program(open_app_)) soonest = std::min(soonest, session_->program(open_app_)->next_change());
    if (asking_pin_ && guard_ && guard_->wait(now_) > 0) soonest = std::min(soonest, 1.0f); // the countdown
    if (session_->device.reduce_motion) return soonest;
    const bool live = session_->device.wallpaper != static_cast<int>(Scene::picture);
    if (live && !battery_saver_ && wallpaper_visible()) soonest = std::min(soonest, kWallpaperEvery);
    else if (view() == View::start && !editing()) soonest = std::min(soonest, std::max(1.0f / 60, next_flip_ - now_));
    else if (view() == View::lock && !battery_saver_) soonest = std::min(soonest, 1.0f / 20); // the "Swipe up" hint
    return soonest;
}
void Shell::enter_start() { entrance_ = device().reduce_motion ? 1.0f : 0.0f; next_flip_ = now_ + 2.6f; }
void Shell::unlock() {
    if (guard_) {
        asking_pin_ = true;
        wrong_pin_ = false;
        pin_.clear();
        keys_ = policy::keypad(random_);
        unlock_.target = 0;
        focus_ = -1;
        return;
    }
    unlock_.target = 1;
    session_->locked = false;
    enter_start();
}
void Shell::attempt_pin() {
    if (!asking_pin_ || !guard_) return;
    const policy::Attempt result = guard_->enter(pin_, now_);
    pin_.clear();
    wrong_pin_ = result == policy::Attempt::wrong;
    if (result == policy::Attempt::right) {
        asking_pin_ = false;
        session_->locked = false;
        unlock_.target = 1;
        if (device().reduce_motion) unlock_.jump(1);
        enter_start();
    } else keys_ = policy::keypad(random_);
}
void Shell::leave_edit() {
    if (gesture_ == Gesture::carry) gesture_ = Gesture::ignored; // the finger is no longer holding anything
    pressed_tile_ = -1;
    edit_.target = 0; selected_ = -1; aim_tiles();
    for (auto& [id, t] : tiles_) t->lift.target = 0;
}
void Shell::go_to_page(float page) {
    page_.target = page;
    focus_ = -1;
    if (page < 0.5f) {
        jump_.target = 0;
        typing_ = false;
        if (!search_.empty()) search_.clear();
        rebuild_list();
    }
}
void Shell::open(int id) {
    if (!app(id) || unlock_.target < 1) return;
    open_app_ = id;
    opening_ = true;
    typing_ = false;
    focus_ = -1;
    panel_.target = switcher_.target = 0;
    if (device().reduce_motion) { opened_ = 1; panel_.jump(0); switcher_.jump(0); }
    session_->open(id);
    sync();
}
void Shell::close_app() {
    if (Page* page = showing()) page->pointer_cancel();
    opening_ = false;
    focus_ = -1;
    if (device().reduce_motion) { opened_ = 0; open_app_ = -1; }
    rebuild_list(); // recent and most used have changed
}
void Shell::open_panel() {
    if (view() == View::lock) return;
    if (Page* page = showing()) page->pointer_cancel();
    leave_edit();
    panel_.target = 1;
    scroll_[3].offset = scroll_[3].velocity = 0;
    focus_ = -1;
}
void Shell::open_switcher() {
    if (view() == View::lock) return;
    if (Page* page = showing()) page->pointer_cancel();
    leave_edit();
    panel_.target = 0;
    switcher_.target = 1;
    scroll_[2].offset = scroll_[2].velocity = 0;
    focus_ = -1;
}
void Shell::back() {
    sync();
    focus_ = -1;
    switch (view()) {
    case View::lock: asking_pin_ = false; break;
    case View::panel: panel_.target = 0; break;
    case View::switcher: switcher_.target = 0; break;
    case View::app:
        if (Page* page = showing(); !page || !page->back()) close_app();
        break;
    case View::list:
        if (jump_.target > 0) jump_.target = 0;
        else if (typing_) { typing_ = false; rebuild_list(); }
        else go_to_page(0);
        break;
    case View::start:
        if (editing()) leave_edit();
        break;
    }
}
void Shell::home() {
    sync();
    if (view() == View::lock) return;
    const bool from_app = view() == View::app;
    panel_.target = switcher_.target = 0;
    if (open_app_ >= 0 && opening_) close_app();
    if (!from_app) {
        leave_edit();
        if (page_.target == 0) { scroll_[0].velocity = 0; returning_ = scroll_[0].offset > 0; }
    }
    go_to_page(0);
}
void Shell::lock() {
    if (gesture_ == Gesture::forward) if (Page* page = showing()) page->pointer_cancel();
    if (gesture_ != Gesture::none) gesture_ = Gesture::ignored;
    for (Scroller& s : scroll_) s.held = false;
    leave_edit();
    typing_ = false;
    asking_pin_ = false;
    pin_.clear();
    session_->locked = true;
    focus_ = -1;
    panel_.target = switcher_.target = 0;
    panel_.jump(0); switcher_.jump(0);
    unlock_.target = 0;
    if (device().reduce_motion) unlock_.jump(0);
}
void Shell::power() {
    if (screen_on_) { lock(); unlock_.jump(0); set_screen_on(false); }
    else set_screen_on(true);
}
void Shell::volume(int step) {
    Device& d = device();
    int& level = d.sounding ? d.media_volume : d.ringer;
    level = std::clamp(level + std::clamp(step, -1, 1), 0, 15);
    volume_media_ = d.sounding;
    volume_for_ = 2;
}
void Shell::type(std::string_view text) {
    sync();
    if (!screen_on_) return;
    if (view() == View::lock) {
        if (!asking_pin_) return;
        for (const char c : text) {
            if (c >= '0' && c <= '9' && pin_.size() < 16) pin_ += c;
            else if (c == '\n') attempt_pin();
        }
        return;
    }
    if (Page* page = showing()) { page->type(text); sync(); return; }
    if (view() == View::app || view() == View::panel || view() == View::switcher) return;
    if (view() == View::start && !editing() && text != "\n") go_to_page(1);
    if (view() != View::list || search_.size() + text.size() > 40) return;
    if (text == "\n") { typing_ = false; rebuild_list(); return; }
    search_ += text;
    jump_.target = 0;
    focus_ = -1;
    scroll_[1].offset = scroll_[1].velocity = 0;
    rebuild_list();
}
void Shell::backspace() {
    if (view() == View::lock) { if (!pin_.empty()) pin_.pop_back(); return; }
    if (Page* page = showing()) { page->backspace(); sync(); return; }
    if (view() != View::list || search_.empty()) return;
    while (search_.size() > 1 && (static_cast<unsigned char>(search_.back()) & 0xc0) == 0x80) search_.pop_back();
    search_.pop_back();
    rebuild_list();
}

// ---------------------------------------------------------------- keyboard highlight
std::vector<Element> Shell::ordered() const {
    std::vector<Element> all = elements();
    auto group = [this](const Element& e) { return e.name == "Quick settings" ? 2 : e.area.y >= height_ - nav() ? 1 : 0; };
    std::ranges::stable_sort(all, [&](const Element& a, const Element& b) {
        if (group(a) != group(b)) return group(a) < group(b);
        if (std::fabs(a.area.y - b.area.y) > 4) return a.area.y < b.area.y;
        return a.area.x < b.area.x;
    });
    return all;
}
void Shell::focus_move(int step) {
    const auto all = ordered();
    if (all.empty()) return;
    const int count = static_cast<int>(all.size());
    focus_ = focus_ < 0 ? (step > 0 ? 0 : count - 1) : (focus_ + step + count) % count;
    const Element& e = all[static_cast<std::size_t>(focus_)];
    // Bring it into sight.
    const View v = view();
    if ((v != View::start && v != View::list) || e.area.y >= height_ - nav() || e.name == "Quick settings") return;
    const float top = v == View::list ? kListTop : kTop, bottom = height_ - nav() - 8;
    Scroller& s = scroller();
    const float shift = e.area.bottom() > bottom ? e.area.bottom() - bottom : e.area.y < top ? e.area.y - top : 0;
    s.offset = std::clamp(s.offset + shift, 0.0f, s.limit);
}
void Shell::key(Key k) {
    sync();
    if (!screen_on_) return;
    if (view() == View::lock) {
        if (!asking_pin_) {
            if (k == Key::enter) { unlock(); if (device().reduce_motion) unlock_.jump(unlock_.target); }
            return;
        }
    }
    if (k == Key::down || k == Key::right) focus_move(1);
    else if (k == Key::up || k == Key::left) focus_move(-1);
    else if (focus_ >= 0) {
        const auto all = ordered();
        if (focus_ >= static_cast<int>(all.size())) { focus_ = -1; return; }
        const Vec2 at = all[static_cast<std::size_t>(focus_)].area.centre();
        const int keep = focus_;
        const View before = view();
        pointer_cancel();
        pointer_down(at);
        pointer_up();
        focus_ = view() == before ? keep : -1;
    }
}

// ---------------------------------------------------------------- touch
void Shell::pointer_down(Vec2 at) {
    sync();
    if (!screen_on_) return;
    if (gesture_ != Gesture::none) return; // one finger at a time
    returning_ = false;
    focus_ = -1;
    // Touching a turning page stops it there; that touch does nothing else.
    page_held_ = view() == View::start && at.y < height_ - nav() && std::fabs(page_.value - page_.target) > 0.02f;
    if (view() == View::list) page_held_ = at.y < height_ - nav() && std::fabs(page_.value - page_.target) > 0.02f;
    if (page_held_) page_.velocity = 0;
    start_ = at_ = at;
    pressed_for_ = since_move_ = speed_x_ = speed_y_ = 0;
    pressed_tile_ = -1;
    gesture_ = Gesture::undecided;
    const View v = view();
    edge_ = at.y >= kStatus && at.y < height_ - nav() && back_swipes() ? (at.x < kEdgeSwipe ? 1 : at.x > width_ - kEdgeSwipe ? -1 : 0) : 0;
    if (v == View::lock) { unlock_from_ = unlock_.value; return; }
    if (at.y >= height_ - nav() || at.y < kStatus) return;
    if (v == View::app) {
        if (Page* page = showing(); page && opened_ >= 1) {
            gesture_ = Gesture::forward;
            page->pointer_down(at, page_area());
        }
        return;
    }
    page_from_ = page_.value;
    if (page_held_) pressed_for_ = -1e6f;
    Scroller& s = scroller();
    if (std::fabs(s.velocity) > 30) pressed_for_ = -1e6f; // this touch only catches the moving page
    s.velocity = 0;
    s.held = true;
    if (v == View::start) {
        pressed_tile_ = tile_at(at);
        if (editing() && pressed_tile_ != selected_) pressed_tile_ = -1;
        if (pressed_tile_ >= 0 && !editing() && pressed_for_ >= 0) { // lean towards the finger
            Tile& t = *tiles_.at(pressed_tile_);
            const Rect r = tile_rect(pressed_tile_);
            const Vec2 d = at - r.centre();
            t.tilt_y.target = 0.30f * std::clamp(d.x / (r.w / 2), -1.0f, 1.0f) * std::min(1.0f, 130 / r.w);
            t.tilt_x.target = 0.30f * std::clamp(d.y / (r.h / 2), -1.0f, 1.0f) * std::min(1.0f, 130 / r.h);
            t.press.target = 1;
        }
    }
}
void Shell::pointer_move(Vec2 at) {
    if (gesture_ == Gesture::none) return;
    const Vec2 step = at - at_, total = at - start_;
    const float dt = std::max(since_move_, 1.0f / 240);
    speed_x_ = mix(speed_x_, step.x / dt, 0.45f);
    speed_y_ = mix(speed_y_, step.y / dt, 0.45f);
    since_move_ = 0;
    at_ = at;
    const bool inward = edge_ != 0 && total.x * static_cast<float>(edge_) > kSlop && std::fabs(total.x) > std::fabs(total.y) * 1.2f;
    if (gesture_ == Gesture::forward) {
        Page* page = showing();
        if (inward) { // it was a swipe back after all, not the app's
            if (page) page->pointer_cancel();
            gesture_ = Gesture::back;
        } else if (page) page->pointer_move(at);
        return;
    }
    if (gesture_ == Gesture::undecided && std::hypot(total.x, total.y) > kSlop) {
        for (auto& [id, t] : tiles_) t->tilt_x.target = t->tilt_y.target = t->press.target = 0;
        const View v = view();
        const bool down = total.y > std::fabs(total.x), up = -total.y > std::fabs(total.x);
        if (v == View::lock) gesture_ = asking_pin_ ? Gesture::ignored : Gesture::unlock;
        else if (inward) gesture_ = Gesture::back;
        else if (start_.y >= height_ - nav() && up) gesture_ = Gesture::rise;
        else if (start_.y < kStatus && down) { gesture_ = Gesture::pull; open_panel(); panel_.jump(0); panel_.target = 1; }
        else if (start_.y >= height_ - nav() || start_.y < kStatus || jump_.target > 0) gesture_ = Gesture::ignored;
        else if (v == View::panel) {
            // Up closes it once there is nothing more to scroll to.
            if (up && scroll_[3].offset >= scroll_[3].limit - 0.5f) gesture_ = Gesture::push;
            else if (start_.y >= 170 && start_.y < 214 && std::fabs(total.x) > std::fabs(total.y)) gesture_ = Gesture::ignored;
            else gesture_ = Gesture::scroll;
        } else if (v == View::switcher) gesture_ = Gesture::scroll;
        else if (v == View::app) gesture_ = Gesture::ignored;
        else if (editing() && pressed_tile_ >= 0) {
            gesture_ = Gesture::carry;
            grab_ = start_ - Vec2{tile_rect(selected_).x, tile_rect(selected_).y};
            carry_origin_ = grid_;
        } else if (!editing() && std::fabs(total.x) > std::fabs(total.y) * 1.2f) gesture_ = Gesture::page;
        else { gesture_ = Gesture::scroll; page_held_ = false; }
    }
    // The brightness bar follows the finger.
    if (view() == View::panel && start_.y >= 170 && start_.y < 214 && gesture_ != Gesture::push && gesture_ != Gesture::scroll)
        device().brightness = clamp01((at.x - 20) / (width_ - 40));
    switch (gesture_) {
    case Gesture::unlock: unlock_.jump(clamp01(unlock_from_ - total.y / height_)); unlock_.target = 0; break;
    case Gesture::page: page_.jump(std::clamp(page_from_ - total.x / width_, -0.06f, 1.06f)); page_.target = page_from_ > 0.5f ? 1 : 0; break;
    case Gesture::pull: panel_.jump(clamp01(total.y / (height_ - 88))); panel_.target = 1; break;
    case Gesture::push: panel_.jump(clamp01(1 + total.y / (height_ - 88))); panel_.target = 1; break;
    case Gesture::scroll: scroller().drag(-step.y); break;
    case Gesture::carry: carry_to(at); break;
    default: break;
    }
}
void Shell::carry_to(Vec2 at) {
    Tile& t = *tiles_.at(selected_);
    const Vec2 corner = at - grab_ + Vec2{0, scroll_[0].offset};
    t.x.jump(corner.x);
    t.y.jump(corner.y);
    const float pitch = (width_ - 2 * kMargin + kGap) / kColumns;
    const int column = static_cast<int>(std::lround((corner.x - kMargin) / pitch)), row = static_cast<int>(std::lround((corner.y - kTop) / pitch));
    if (column != aim_column_ || row != aim_row_) { aim_column_ = column; aim_row_ = row; aimed_for_ = 0; }
}
void Shell::pointer_up() {
    const Gesture g = gesture_;
    gesture_ = Gesture::none;
    page_held_ = false;
    if (since_move_ > 0.09f) speed_x_ = speed_y_ = 0; // the finger had stopped
    for (Scroller& s : scroll_) s.held = false;
    for (auto& [id, t] : tiles_) t->tilt_x.target = t->tilt_y.target = t->press.target = 0;
    switch (g) {
    case Gesture::undecided: if (pressed_for_ >= 0) tap(at_); break;
    case Gesture::forward: if (Page* page = showing()) page->pointer_up(); break;
    case Gesture::back:
        if ((at_.x - start_.x) * static_cast<float>(edge_) > kSwipe || speed_x_ * static_cast<float>(edge_) > 400) back();
        break;
    case Gesture::rise:
        if (start_.y - at_.y > kSwipe || speed_y_ < -500) home();
        break;
    case Gesture::scroll: scroller().velocity = std::clamp(-speed_y_, -5200.0f, 5200.0f); break;
    case Gesture::page: {
        const float travel = page_.value - page_from_;
        const bool turn = std::fabs(speed_x_) > 260 ? (speed_x_ < 0) == (page_from_ < 0.5f) : std::fabs(travel) > 0.4f;
        go_to_page((page_from_ > 0.5f) != turn ? 1.0f : 0.0f);
        page_.velocity = -speed_x_ / width_;
        break;
    }
    case Gesture::pull:
        panel_.velocity = speed_y_ / height_;
        panel_.target = panel_.value > 0.3f || speed_y_ > 500 ? 1.0f : 0.0f;
        break;
    case Gesture::push:
        panel_.velocity = speed_y_ / height_;
        panel_.target = panel_.value < 0.7f || speed_y_ < -500 ? 0.0f : 1.0f;
        break;
    case Gesture::unlock:
        unlock_.velocity = -speed_y_ / height_;
        if (unlock_.value > 0.29f || speed_y_ < -500) unlock();
        else unlock_.target = 0;
        break;
    case Gesture::carry: aim_column_ = aim_row_ = -1; aim_tiles(); break;
    default: break;
    }
    pressed_tile_ = -1;
    sync();
}
void Shell::pointer_cancel() {
    if (gesture_ == Gesture::carry) grid_ = carry_origin_;
    if (gesture_ == Gesture::forward) { if (Page* page = showing()) page->pointer_cancel(); gesture_ = Gesture::ignored; }
    if (gesture_ == Gesture::undecided) gesture_ = Gesture::ignored;
    speed_x_ = speed_y_ = 0;
    pointer_up();
    aim_tiles();
}
void Shell::tap(Vec2 at) {
    if (view() == View::lock) {
        if (asking_pin_) {
            std::vector<Spot> spots;
            Frame f(nullptr, font_, device(), spots);
            pin_screen(f);
            if (const Spot* s = spot_at(spots, at); s && s->tap) s->tap();
            return;
        }
        // A small bounce shows which way to go.
        unlock_.velocity = device().reduce_motion ? 0.0f : 1.1f;
        unlock_.target = 0;
        return;
    }
    if (at.y >= height_ - nav()) {
        if (!device().nav_buttons) return;
        const float third = width_ / 3;
        if (at.x < third) back();
        else if (at.x < 2 * third) home();
        else if (view() == View::list) go_to_page(0);
        else {
            if (open_app_ >= 0 && opening_) close_app();
            panel_.target = switcher_.target = 0;
            leave_edit();
            go_to_page(1);
        }
        return;
    }
    if (at.y < kStatus) {
        if (view() == View::panel) panel_.target = 0;
        else open_panel();
        return;
    }
    if (view() == View::app) return;
    if (view() == View::panel || view() == View::switcher) {
        std::vector<Spot> spots;
        Frame f(nullptr, font_, device(), spots);
        if (view() == View::panel) panel_screen(f);
        else switcher_screen(f);
        if (const Spot* s = spot_at(spots, at); s && s->tap) s->tap();
        return;
    }
    if (view() == View::list) {
        if (jump_.target > 0) {
            for (int i = 0; i < 26; ++i) {
                if (!letter_rect(i).contains(at)) continue;
                const auto row = std::ranges::find_if(rows_, [i](const Row& r) { return r.app < 0 && r.letter == 'A' + i; });
                if (row == rows_.end()) return;
                scroll_[1].offset = std::min(row->y, scroll_[1].limit);
                scroll_[1].velocity = 0;
            }
            jump_.target = 0;
            return;
        }
        std::vector<Spot> spots;
        Frame f(nullptr, font_, device(), spots);
        list_screen(f);
        if (const Spot* s = spot_at(spots, at); s && s->tap) s->tap();
        return;
    }
    if (editing()) {
        if (selected_ >= 0 && resize_button().contains(at)) {
            grid_.resize(selected_, next_size(grid_.find(selected_)->size));
            aim_tiles();
        } else if (selected_ >= 0 && unpin_button().contains(at)) {
            grid_.remove(selected_);
            selected_ = -1;
            aim_tiles();
            if (grid_.tiles().empty()) leave_edit();
        } else if (const int id = tile_at(at); id >= 0 && id != selected_) {
            selected_ = id;
            for (auto& [other, t] : tiles_) t->lift.target = other == id ? 1 : 0;
        } else leave_edit();
        return;
    }
    if (const int id = tile_at(at); id >= 0) open(id);
}
void Shell::hold() {
    const View v = view();
    if (v != View::lock && start_.y >= height_ - nav()) { // holding Back shows the open apps
        if (device().nav_buttons && start_.x < width_ / 3) { open_switcher(); gesture_ = Gesture::ignored; }
        return;
    }
    if (v == View::start && !editing() && pressed_tile_ >= 0) {
        selected_ = pressed_tile_;
        edit_.target = 1;
        for (auto& [id, t] : tiles_) { t->lift.target = id == selected_ ? 1 : 0; t->tilt_x.target = t->tilt_y.target = t->press.target = 0; }
        scroll_[0].held = false;
        gesture_ = Gesture::carry;
        grab_ = at_ - Vec2{tile_rect(selected_).x, tile_rect(selected_).y};
        carry_origin_ = grid_;
        aim_column_ = aim_row_ = -1;
        aim_tiles();
    } else if (v == View::list && jump_.target == 0 && at_.y >= kStatus) { // pin to Start and show it there
        const int i = list_row_at(at_);
        if (i < 0 || rows_[static_cast<std::size_t>(i)].app < 0 || !rows_[static_cast<std::size_t>(i)].title.empty()) return;
        const int id = rows_[static_cast<std::size_t>(i)].app;
        pin(id, Size::medium);
        gesture_ = Gesture::ignored;
        for (Scroller& s : scroll_) s.held = false;
        go_to_page(0);
        const Rect r = home_rect(*grid_.find(id));
        scroll_[0].offset = std::clamp(r.centre().y - height_ / 2, 0.0f, scroll_[0].limit);
        Tile& t = *tiles_.at(id);
        t.press.jump(device().reduce_motion ? 0.0f : 6.0f);
        t.press.target = 0;
    }
}

// ---------------------------------------------------------------- time
void Shell::advance(float seconds) {
    const float dt = std::clamp(seconds, 0.0f, 0.25f);
    const bool still = device().reduce_motion;
    now_ += dt;
    sync();
    session_->advance(dt);
    sync();
    volume_for_ = std::max(0.0f, volume_for_ - dt);
    // Up from the bottom and resting there: the open apps.
    if (gesture_ == Gesture::rise && since_move_ > 0.3f && start_.y - at_.y > kSwipe) { open_switcher(); gesture_ = Gesture::ignored; }
    if (gesture_ != Gesture::none) {
        since_move_ += dt;
        const bool waiting = pressed_for_ >= 0 && pressed_for_ < kHold;
        pressed_for_ += dt;
        if (gesture_ == Gesture::undecided && waiting && pressed_for_ >= kHold) hold();
    }
    if (gesture_ == Gesture::carry) {
        aimed_for_ += dt;
        if (aim_column_ != -1 && aimed_for_ > 0.10f && aimed_for_ - dt <= 0.10f) {
            // Always from where things were, so tiles return as the finger moves on.
            grid_ = carry_origin_;
            grid_.move(selected_, aim_column_, aim_row_);
            aim_tiles();
        }
        const float edge = at_.y > height_ - nav() - 60 ? at_.y - (height_ - nav() - 60) : at_.y < kStatus + 50 ? at_.y - (kStatus + 50) : 0;
        if (edge != 0) {
            scroll_[0].offset = std::clamp(scroll_[0].offset + edge * 7 * dt, 0.0f, scroll_[0].limit);
            carry_to(at_);
        }
    }
    for (Spring* s : {&unlock_, &page_, &edit_, &jump_, &panel_, &switcher_}) {
        if (dragged(*s)) continue;
        if (still) s->jump(s->target); else s->step(dt);
    }
    for (Scroller& s : scroll_) s.step(dt);
    if (returning_) {
        scroll_[0].offset *= std::exp(-11 * dt);
        if (scroll_[0].offset < 0.4f || still) { scroll_[0].offset = 0; returning_ = false; }
    }
    if (scene_fade_ < 1 && (scene_fade_ = std::min(1.0f, scene_fade_ + dt / 0.9f)) >= 1) old_wallpaper_.resize(0, 0);
    entrance_ = still ? 1 : std::min(1.0f, entrance_ + dt / kEntrance);
    const float goal = opening_ ? 1.0f : 0.0f;
    opened_ = still ? goal : goal > opened_ ? std::min(goal, opened_ + dt / kOpen) : std::max(goal, opened_ - dt / (kOpen * 0.8f));
    if (!opening_ && opened_ <= 0) open_app_ = -1;
    // New content turns into place; each tile only so often.
    const bool quiet = calm();
    for (auto& [id, t] : tiles_) {
        t->each([&](Spring& s) { still ? s.jump(s.target) : s.step(dt); });
        if (t->flip < 1) { t->flip = still ? 1 : std::min(1.0f, t->flip + dt / 0.7f); if (t->flip >= 1) t->face = t->next_face; }
        const std::uint32_t revision = session_->revision(id);
        if (revision == t->seen || t->flip < 1) continue;
        const App* a = app(id);
        const Placement* p = grid_.find(id);
        const bool can_turn = quiet && !still && p && p->size != Size::small && a && a->state != Attention::stopped;
        if (can_turn && now_ - t->turned < kSameTile) continue; // shortly
        t->seen = revision;
        t->face = t->next_face = 0;
        if (can_turn) { t->flip = 0; t->turned = now_; }
    }
    // Tiles take turns showing their other side.
    if (!quiet) next_flip_ = std::max(next_flip_, now_ + 0.8f);
    else if (now_ >= next_flip_ && !still) {
        const auto& all = grid_.tiles();
        for (std::size_t tries = 0; tries < all.size(); ++tries) {
            const Placement& p = all[flip_turn_++ % all.size()];
            const App* a = app(p.id);
            const Rect r = tile_rect(p.id);
            Tile& t = *tiles_.at(p.id);
            if (p.size == Size::small || a->faces.size() < 2 || a->state == Attention::stopped || t.flip < 1 || r.bottom() < kStatus || r.y > height_ - nav()) continue;
            t.next_face = (t.face + 1) % a->faces.size();
            t.flip = 0;
            t.turned = now_;
            break;
        }
        next_flip_ = now_ + kTurnEvery;
    }
    // Start and the lock screen may show a different picture now.
    if (device().wallpaper != shown_wallpaper_) {
        if (shown_wallpaper_ >= 0 && wallpaper_.width() > 0) {
            old_wallpaper_ = wallpaper_;
            scene_fade_ = still ? 1.0f : 0.0f;
        }
        shown_wallpaper_ = device().wallpaper;
        wallpaper_key_ = -1;
    }
}
} // namespace parama::start
