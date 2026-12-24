#include "parama/start/shell.hpp"
#include <cctype>
namespace parama::start {
using namespace ui;
namespace {
constexpr float kStatus = 36, kNav = 52, kMargin = 14, kGap = 10, kTop = kStatus + 8;
constexpr float kRow = 53, kListTop = kStatus + 84;
constexpr float kHold = 0.45f, kSlop = 9;
constexpr float kWallpaperEvery = 1.0f / 20;
constexpr float kEntrance = 0.75f, kOpen = 0.55f;
constexpr Color kWhite = rgb(0xffffff), kBlack = rgb(0x000000), kGrey = rgb(0xb4b4bd);
constexpr std::size_t kMaxFaces = 4, kMaxTitle = 48, kMaxBody = 200, kMaxName = 40;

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
void limit(std::string& s, std::size_t bytes) {
    if (s.size() <= bytes) return;
    s.resize(bytes);
    while (!s.empty() && (static_cast<unsigned char>(s.back()) & 0xc0) == 0x80) s.pop_back();
    if (!s.empty() && static_cast<unsigned char>(s.back()) >= 0xc0) s.pop_back();
}
App bounded(App a) {
    limit(a.name, kMaxName);
    if (a.faces.size() > kMaxFaces) a.faces.resize(kMaxFaces);
    if (a.faces.empty()) a.faces.emplace_back();
    for (Face& f : a.faces) { limit(f.title, kMaxTitle); limit(f.body, kMaxBody); limit(f.big, 8); }
    a.count = std::clamp(a.count, 0, 999);
    return a;
}
char lower(char c) { return static_cast<char>(std::tolower(static_cast<unsigned char>(c))); }
bool matches(const std::string& name, const std::string& typed) { // at the start of any word
    for (std::size_t i = 0; i + typed.size() <= name.size(); ++i) {
        if (i > 0 && name[i - 1] != ' ') continue;
        if (std::equal(typed.begin(), typed.end(), name.begin() + static_cast<std::ptrdiff_t>(i), [](char a, char b) { return lower(a) == lower(b); })) return true;
    }
    return false;
}
} // namespace

struct Shell::Tile {
    Spring x, y, w, h, tilt_x, tilt_y, press, lift;
    std::size_t face = 0, next_face = 0;
    float flip = 1; // 1 = at rest
    Surface front, back;
    std::string front_key, back_key;
    std::uint32_t revision = 0;
    bool placed = false;
    Rect rect() const { return {x.value, y.value, w.value, h.value}; }
    template <typename F> void each(F f) { for (Spring* s : {&x, &y, &w, &h, &tilt_x, &tilt_y, &press, &lift}) f(*s); }
    bool resting() const {
        for (const Spring* s : {&x, &y, &w, &h, &tilt_x, &tilt_y, &press, &lift}) if (!s->resting()) return false;
        return flip >= 1;
    }
};

Shell::Shell(Font& font, std::vector<App> apps, float width, float height) : font_(font), width_(width), height_(height) {
    for (App& a : apps) if (!app(a.id)) apps_.push_back(bounded(std::move(a)));
    std::ranges::sort(apps_, [](const App& a, const App& b) {
        return std::ranges::lexicographical_compare(a.name, b.name, {}, lower, lower);
    });
    edit_.stiffness = 420; edit_.damping = 34;
    unlock_.stiffness = 210; unlock_.damping = 27;
    page_.stiffness = 260; page_.damping = 30;
    jump_.stiffness = 300; jump_.damping = 32;
    rebuild_list();
}
Shell::~Shell() = default;
const App* Shell::app(int id) const {
    const auto it = std::ranges::find(apps_, id, &App::id);
    return it == apps_.end() ? nullptr : &*it;
}
void Shell::update(App next) {
    const auto it = std::ranges::find(apps_, next.id, &App::id);
    if (it == apps_.end()) return;
    next.name = it->name; next.icon = it->icon; next.android = it->android; // an app cannot disguise itself
    *it = bounded(std::move(next));
    if (const auto t = tiles_.find(it->id); t != tiles_.end()) {
        ++t->second->revision;
        t->second->face = t->second->next_face = 0;
        t->second->flip = 1;
    }
}
void Shell::pin(int id, Size size) {
    if (!app(id)) return;
    grid_.add(id, size);
    aim_tiles();
}
void Shell::set_time(float hour, std::string clock, std::string date) {
    if (clock != clock_) for (auto& [id, t] : tiles_) ++t->revision;
    hour_ = hour;
    limit(clock, 8); limit(date, 40);
    clock_ = std::move(clock); date_ = std::move(date);
}
void Shell::set_accent(Color color) { accent_ = color; for (auto& [id, t] : tiles_) ++t->revision; }
void Shell::set_scene(Scene scene) {
    if (scene == scene_) return;
    scene_ = scene;
    old_wallpaper_ = wallpaper_;
    scene_fade_ = reduce_motion_ || old_wallpaper_.width() == 0 ? 1.0f : 0.0f;
    wallpaper_key_ = -1;
}
void Shell::set_reduce_motion(bool on) { reduce_motion_ = on; }
void Shell::set_battery_saver(bool on) {
    if (on && !battery_saver_) still_time_ = now_;
    battery_saver_ = on;
}
void Shell::set_screen_on(bool on) {
    if (!on) pointer_cancel();
    screen_on_ = on;
}

// ---------------------------------------------------------------- layout
Rect Shell::home_rect(const Placement& p) const {
    const float cell = (width_ - 2 * kMargin - (kColumns - 1) * kGap) / kColumns, pitch = cell + kGap;
    const Cells c = cells(p.size);
    return {kMargin + static_cast<float>(p.column) * pitch, kTop + static_cast<float>(p.row) * pitch,
            static_cast<float>(c.w) * pitch - kGap, static_cast<float>(c.h) * pitch - kGap};
}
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
            t->placed = true;
        }
        if (!carried) { t->x.target = r.x; t->y.target = r.y; }
        t->w.target = r.w; t->h.target = r.h;
    }
    const float pitch = (width_ - 2 * kMargin + kGap) / kColumns;
    const float content = kTop + static_cast<float>(grid_.rows()) * pitch + (editing() ? 90.0f : 10.0f);
    scroll_[0].limit = std::max(0.0f, content - (height_ - kNav));
}
void Shell::rebuild_list() {
    rows_.clear();
    float y = 0;
    char last = 0;
    for (const App& a : apps_) {
        if (!search_.empty() && !matches(a.name, search_)) continue;
        const char letter = a.name.empty() || !std::isalpha(static_cast<unsigned char>(a.name[0])) ? '#' : static_cast<char>(std::toupper(static_cast<unsigned char>(a.name[0])));
        if (letter != last && search_.empty()) { rows_.push_back({letter, -1, y}); y += kRow; last = letter; }
        rows_.push_back({letter, a.id, y});
        y += kRow;
    }
    scroll_[1].limit = std::max(0.0f, kListTop + y + 8 - (height_ - kNav));
    scroll_[1].offset = std::min(scroll_[1].offset, scroll_[1].limit);
}
Rect Shell::tile_rect(int id) const {
    const auto t = tiles_.find(id);
    return t == tiles_.end() ? Rect{} : t->second->rect().moved(0, -scroll_[0].offset);
}
int Shell::tile_at(Vec2 at) const {
    if (at.y >= height_ - kNav || at.y < kStatus) return -1;
    if (selected_ >= 0 && tile_rect(selected_).contains(at)) return selected_;
    for (const Placement& p : grid_.tiles()) if (tile_rect(p.id).contains(at)) return p.id;
    return -1;
}
int Shell::list_row_at(Vec2 at) const {
    if (at.y < kListTop - 6 || at.y >= height_ - kNav) return -1;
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
    if (open_app_ >= 0 && opening_) return View::app;
    return page_.target > 0.5f ? View::list : View::start;
}
bool Shell::wallpaper_visible() const { return !(open_app_ >= 0 && opened_ >= 1 && unlock_.resting() && unlock_.value >= 1); }
bool Shell::moving() const {
    if (gesture_ != Gesture::none && gesture_ != Gesture::ignored) return true;
    if (!unlock_.resting() || !page_.resting() || !edit_.resting() || !jump_.resting()) return true;
    if (!scroll_[0].resting() || !scroll_[1].resting()) return true;
    if (entrance_ < 1 || returning_ || scene_fade_ < 1 || opened_ != (opening_ ? 1.0f : 0.0f)) return true;
    if (!reduce_motion_ && editing()) return true; // tiles float gently while editing
    return std::ranges::any_of(tiles_, [](const auto& t) { return !t.second->resting(); });
}
bool Shell::dragged(const Spring& s) const {
    return (gesture_ == Gesture::unlock && &s == &unlock_) || (gesture_ == Gesture::page && &s == &page_) || (page_held_ && &s == &page_);
}
float Shell::next_frame_in() const {
    constexpr float never = std::numeric_limits<float>::infinity();
    if (!screen_on_) return never;
    if (moving()) return 0;
    if (reduce_motion_ || !wallpaper_visible()) return never;
    if (!battery_saver_) return kWallpaperEvery;
    // Only the next tile turn is left to wake for.
    return view() == View::start && !editing() ? std::max(1.0f / 60, next_flip_ - now_) : never;
}
void Shell::enter_start() { entrance_ = reduce_motion_ ? 1.0f : 0.0f; next_flip_ = now_ + 2.6f; }
void Shell::leave_edit() {
    if (gesture_ == Gesture::carry) gesture_ = Gesture::ignored; // the finger is no longer holding anything
    pressed_tile_ = -1;
    edit_.target = 0; selected_ = -1; aim_tiles(); for (auto& [id, t] : tiles_) t->lift.target = 0; }
void Shell::go_to_page(float page) { page_.target = page; if (page < 0.5f) { jump_.target = 0; if (!search_.empty()) { search_.clear(); rebuild_list(); } } }
void Shell::open(int id) {
    if (!app(id)) return;
    open_app_ = id;
    opening_ = true;
    if (reduce_motion_) opened_ = 1;
}
void Shell::back() {
    if (view() == View::app) opening_ = false;
    else if (jump_.target > 0) jump_.target = 0;
    else if (editing()) leave_edit();
    else if (view() == View::list) go_to_page(0);
    if (reduce_motion_ && !opening_) opened_ = 0;
}
void Shell::home() {
    if (view() == View::lock) return;
    if (view() == View::app) opening_ = false;
    else { leave_edit(); if (page_.target == 0) { scroll_[0].velocity = 0; returning_ = scroll_[0].offset > 0; } }
    go_to_page(0);
    if (reduce_motion_) opened_ = 0;
}
void Shell::lock() {
    if (gesture_ != Gesture::none) gesture_ = Gesture::ignored;
    for (Scroller& s : scroll_) s.held = false;
    leave_edit();
    unlock_.target = 0;
    if (reduce_motion_) unlock_.jump(0);
}
void Shell::type(std::string_view text) {
    if (view() == View::start && !editing()) go_to_page(1);
    if (view() != View::list || search_.size() + text.size() > 40) return;
    search_ += text;
    jump_.target = 0;
    scroll_[1].offset = scroll_[1].velocity = 0;
    rebuild_list();
}
void Shell::backspace() {
    if (view() != View::list || search_.empty()) return;
    while (search_.size() > 1 && (static_cast<unsigned char>(search_.back()) & 0xc0) == 0x80) search_.pop_back();
    search_.pop_back();
    rebuild_list();
}

// ---------------------------------------------------------------- touch
void Shell::pointer_down(Vec2 at) {
    if (gesture_ != Gesture::none) return; // one finger at a time
    returning_ = false;
    // Touching a turning page stops it there; that touch does nothing else.
    page_held_ = at.y < height_ - kNav && std::fabs(page_.value - page_.target) > 0.02f;
    if (page_held_) page_.velocity = 0;
    start_ = at_ = at;
    pressed_for_ = since_move_ = speed_x_ = speed_y_ = 0;
    pressed_tile_ = -1;
    gesture_ = Gesture::undecided;
    if (view() == View::lock) { unlock_from_ = unlock_.value; return; }
    if (at.y >= height_ - kNav || view() == View::app) return;
    page_from_ = page_.value;
    if (page_held_) pressed_for_ = -1e6f;
    Scroller& s = scroll_[page_.target > 0.5f ? 1 : 0];
    if (std::fabs(s.velocity) > 30) pressed_for_ = -1e6f; // this touch only catches the moving page
    s.velocity = 0;
    s.held = true;
    if (view() == View::start) {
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
    if (gesture_ == Gesture::undecided && std::hypot(total.x, total.y) > kSlop) {
        for (auto& [id, t] : tiles_) t->tilt_x.target = t->tilt_y.target = t->press.target = 0;
        const View v = view();
        if (v == View::lock) gesture_ = Gesture::unlock;
        else if (v == View::app || start_.y >= height_ - kNav || jump_.target > 0) gesture_ = Gesture::ignored;
        else if (editing() && pressed_tile_ >= 0) {
            gesture_ = Gesture::carry;
            grab_ = start_ - Vec2{tile_rect(selected_).x, tile_rect(selected_).y};
            carry_origin_ = grid_;
        } else if (!editing() && std::fabs(total.x) > std::fabs(total.y) * 1.2f) gesture_ = Gesture::page;
        else { gesture_ = Gesture::scroll; page_held_ = false; }
    }
    switch (gesture_) {
    case Gesture::unlock: unlock_.jump(clamp01(unlock_from_ - total.y / height_)); unlock_.target = 0; break;
    case Gesture::page: page_.jump(std::clamp(page_from_ - total.x / width_, -0.06f, 1.06f)); page_.target = page_from_ > 0.5f ? 1 : 0; break;
    case Gesture::scroll: scroll_[page_.target > 0.5f ? 1 : 0].drag(-step.y); break;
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
    case Gesture::scroll: scroll_[page_.target > 0.5f ? 1 : 0].velocity = std::clamp(-speed_y_, -5200.0f, 5200.0f); break;
    case Gesture::page: {
        const float travel = page_.value - page_from_;
        const bool turn = std::fabs(speed_x_) > 260 ? (speed_x_ < 0) == (page_from_ < 0.5f) : std::fabs(travel) > 0.4f;
        go_to_page((page_from_ > 0.5f) != turn ? 1.0f : 0.0f);
        page_.velocity = -speed_x_ / width_;
        break;
    }
    case Gesture::unlock:
        unlock_.velocity = -speed_y_ / height_;
        if (unlock_.value > 0.29f || speed_y_ < -500) { unlock_.target = 1; enter_start(); }
        else unlock_.target = 0;
        break;
    case Gesture::carry: aim_column_ = aim_row_ = -1; aim_tiles(); break;
    default: break;
    }
    pressed_tile_ = -1;
}
void Shell::pointer_cancel() {
    if (gesture_ == Gesture::carry) grid_ = carry_origin_;
    if (gesture_ == Gesture::undecided) gesture_ = Gesture::ignored;
    speed_x_ = speed_y_ = 0;
    pointer_up();
    aim_tiles();
}
void Shell::tap(Vec2 at) {
    if (view() == View::lock) { // a small bounce shows which way to go
        unlock_.velocity = reduce_motion_ ? 0.0f : 1.1f;
        unlock_.target = 0;
        return;
    }
    if (at.y >= height_ - kNav) {
        const float third = width_ / 3;
        if (at.x < third) back();
        else if (at.x < 2 * third) home();
        else if (view() == View::app) { opening_ = false; if (reduce_motion_) opened_ = 0; go_to_page(1); }
        else { leave_edit(); go_to_page(page_.target > 0.5f ? 0.0f : 1.0f); }
        return;
    }
    if (view() == View::app) return;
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
        const int i = list_row_at(at);
        if (i < 0) return;
        if (const Row& r = rows_[static_cast<std::size_t>(i)]; r.app >= 0) open(r.app);
        else jump_.target = 1;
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
    if (view() == View::start && !editing() && pressed_tile_ >= 0) {
        selected_ = pressed_tile_;
        edit_.target = 1;
        for (auto& [id, t] : tiles_) { t->lift.target = id == selected_ ? 1 : 0; t->tilt_x.target = t->tilt_y.target = t->press.target = 0; }
        scroll_[0].held = false;
        gesture_ = Gesture::carry;
        grab_ = at_ - Vec2{tile_rect(selected_).x, tile_rect(selected_).y};
        carry_origin_ = grid_;
        aim_column_ = aim_row_ = -1;
        aim_tiles();
    } else if (view() == View::list && jump_.target == 0) { // pin to Start and show it there
        const int i = list_row_at(at_);
        if (i < 0 || rows_[static_cast<std::size_t>(i)].app < 0) return;
        const int id = rows_[static_cast<std::size_t>(i)].app;
        pin(id, Size::medium);
        gesture_ = Gesture::ignored;
        for (Scroller& s : scroll_) s.held = false;
        go_to_page(0);
        const Rect r = home_rect(*grid_.find(id));
        scroll_[0].offset = std::clamp(r.centre().y - height_ / 2, 0.0f, scroll_[0].limit);
        Tile& t = *tiles_.at(id);
        t.press.jump(reduce_motion_ ? 0.0f : 6.0f);
        t.press.target = 0;
    }
}

// ---------------------------------------------------------------- time
void Shell::advance(float seconds) {
    const float dt = std::clamp(seconds, 0.0f, 0.25f);
    now_ += dt;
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
        const float edge = at_.y > height_ - kNav - 60 ? at_.y - (height_ - kNav - 60) : at_.y < kStatus + 50 ? at_.y - (kStatus + 50) : 0;
        if (edge != 0) {
            scroll_[0].offset = std::clamp(scroll_[0].offset + edge * 7 * dt, 0.0f, scroll_[0].limit);
            carry_to(at_);
        }
    }
    for (Spring* s : {&unlock_, &page_, &edit_, &jump_}) {
        if (dragged(*s)) continue;
        if (reduce_motion_) s->jump(s->target); else s->step(dt);
    }
    for (Scroller& s : scroll_) s.step(dt);
    if (returning_) {
        scroll_[0].offset *= std::exp(-11 * dt);
        if (scroll_[0].offset < 0.4f || reduce_motion_) { scroll_[0].offset = 0; returning_ = false; }
    }
    if (scene_fade_ < 1 && (scene_fade_ = std::min(1.0f, scene_fade_ + dt / 0.9f)) >= 1) old_wallpaper_.resize(0, 0);
    entrance_ = reduce_motion_ ? 1 : std::min(1.0f, entrance_ + dt / kEntrance);
    const float goal = opening_ ? 1.0f : 0.0f;
    opened_ = reduce_motion_ ? goal : goal > opened_ ? std::min(goal, opened_ + dt / kOpen) : std::max(goal, opened_ - dt / (kOpen * 0.8f));
    if (!opening_ && opened_ <= 0) open_app_ = -1;
    for (auto& [id, t] : tiles_) {
        t->each([&](Spring& s) { reduce_motion_ ? s.jump(s.target) : s.step(dt); });
        if (t->flip < 1) { t->flip = reduce_motion_ ? 1 : std::min(1.0f, t->flip + dt / 0.7f); if (t->flip >= 1) t->face = t->next_face; }
    }
    // Tiles take turns showing their other side.
    const bool calm = screen_on_ && view() == View::start && !editing() && gesture_ == Gesture::none && entrance_ >= 1 && page_.resting() && opened_ <= 0 && unlock_.value >= 1;
    if (!calm) next_flip_ = std::max(next_flip_, now_ + 0.8f);
    else if (now_ >= next_flip_ && !reduce_motion_) {
        const auto& all = grid_.tiles();
        for (std::size_t tries = 0; tries < all.size(); ++tries) {
            const Placement& p = all[flip_turn_++ % all.size()];
            const App* a = app(p.id);
            const Rect r = tile_rect(p.id);
            if (p.size == Size::small || a->faces.size() < 2 || a->state == Attention::stopped || r.bottom() < kStatus || r.y > height_ - kNav) continue;
            Tile& t = *tiles_.at(p.id);
            t.next_face = (t.face + 1) % a->faces.size();
            t.flip = 0;
            break;
        }
        next_flip_ = now_ + 2.1f;
    }
}

// ---------------------------------------------------------------- drawing
void Shell::draw_tile_face(Canvas& c, const App& a, std::size_t index, Size size, Rect r) const {
    const Face& f = a.faces[std::min(index, a.faces.size() - 1)];
    const bool fresh = a.state == Attention::fresh, stopped = a.state == Attention::stopped;
    const Color ink = fresh ? kBlack : kWhite;
    if (stopped) { c.fill(r, kBlack); c.outline(r, 3, kWhite); }
    else c.fill(r, fresh ? kWhite : a.clear ? kBlack.with_alpha(0.42f) : accent_);
    const float cell = std::min(r.w, r.h);
    if (size == Size::small) {
        draw_icon(c, stopped ? Icon::warning : a.icon, {r.centre().x - cell / 4, r.centre().y - cell / 4, cell / 2, cell / 2}, ink);
        return;
    }
    const float pad = 12;
    const TextStyle name{17, Weight::regular, ink};
    if (stopped) {
        font_.draw(c, font_.wrap(a.name + " stopped", r.w - 2 * pad, 1, {21, Weight::bold, ink})[0], r.x + pad, r.y + 32, {21, Weight::bold, ink});
        float y = r.y + 55;
        for (const auto& line : font_.wrap("Everything else is still running.", r.w - 2 * pad, 3, name)) { font_.draw(c, line, r.x + pad, y, name); y += 21; }
        font_.draw(c, "Tap to open again", r.x + pad, r.bottom() - pad - 2, name);
        return;
    }
    if (f.picture >= 0) {
        const float hours[] = {17.9f, 6.5f, 12.5f, 20.6f, 18.7f, 8.2f};
        WallpaperState s{static_cast<Scene>(f.picture % kScenes), hours[static_cast<std::size_t>(f.picture) % std::size(hours)], 12.0f * static_cast<float>(f.picture + 1), 160.0f * static_cast<float>(f.picture), 0};
        draw_wallpaper(c, r, s);
        font_.draw(c, a.name, r.x + pad, r.bottom() - pad - 1, {17, Weight::regular, kWhite});
        return;
    }
    const bool is_clock = f.big == "@clock";
    const std::string& big = is_clock ? clock_ : f.big;
    const std::string& title = is_clock ? date_ : f.title;
    const bool roomy = size != Size::medium;
    float right = r.right() - pad;
    if (!big.empty()) {
        const TextStyle s{size == Size::large ? 150.0f : roomy ? 98.0f : 74.0f, Weight::thin, ink, -2};
        const float w = font_.width(big, s);
        if (is_clock && roomy) {
            font_.draw(c, big, r.x + pad - 3, r.y + s.size * 0.80f + 6, s);
            font_.draw(c, title, r.x + pad, r.bottom() - pad - 3, {22, Weight::light, ink});
            return;
        }
        font_.draw(c, big, r.right() - pad - w, r.bottom() - pad - 2, s);
        right -= roomy ? w + 10 : 0;
    }
    if (title.empty() && f.body.empty() && big.empty()) draw_icon(c, a.icon, {r.x + pad, r.y + pad, 48, 48}, ink);
    else {
        float y = r.y + (title.empty() ? 14.0f : 33.0f);
        const bool large = size == Size::large;
        const float line_height = large ? 34.0f : 22.0f;
        if (large) y += 14;
        const TextStyle head{large ? 38.0f : roomy ? 24.0f : 20.0f, large ? Weight::light : Weight::semibold, ink}, body{large ? 26.0f : roomy ? 18.0f : 17.0f, large ? Weight::light : Weight::regular, ink};
        if (large) y += 4;
        if (!title.empty()) for (const auto& line : font_.wrap(title, right - r.x - pad, 1, head)) font_.draw(c, line, r.x + pad, y, head);
        const int lines = std::max(1, static_cast<int>((r.bottom() - 34 - y) / line_height));
        for (const auto& line : font_.wrap(f.body, right - r.x - pad, lines, body)) { y += line_height; font_.draw(c, line, r.x + pad, y, body); }
    }
    font_.draw(c, a.name, r.x + pad, r.bottom() - pad - 1, name);
    if (a.count > 0) {
        const std::string n = std::to_string(a.count);
        const TextStyle s{34, Weight::light, ink};
        font_.draw(c, n, r.right() - pad - font_.width(n, s), r.bottom() - pad - 1, s);
    }
}
void Shell::draw_start(Canvas& c, float scale) {
    const Vec2 eye{width_ / 2, height_ / 2};
    const float slide = -page_.value * width_ * 0.45f, fade = clamp01(1 - page_.value * 1.25f);
    if (fade <= 0) return;
    const float leave = open_app_ >= 0 ? opened_ : 0;
    const int first_row = static_cast<int>(scroll_[0].offset / 93);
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
        if (!reduce_motion_ && edit_.value > 0.01f && lift < 0.5f) {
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
        const float flip = t.flip < 1 ? ease_in_out(t.flip) * 3.14159265f : 0;
        const bool second = flip > 1.5707963f;
        const std::size_t face = second ? t.next_face : t.face;
        auto prepare = [&](Surface& s, std::string& key, std::size_t which) {
            const int w = std::max(1, static_cast<int>(std::lround(t.w.value * scale))), h = std::max(1, static_cast<int>(std::lround(t.h.value * scale)));
            std::string want = std::to_string(which) + "/" + std::to_string(t.revision) + "/" + std::to_string(static_cast<int>(p.size));
            if (s.width() == w && s.height() == h && key == want) return;
            s.resize(w, h);
            Canvas tile(s, scale);
            draw_tile_face(tile, a, which, p.size, {0, 0, static_cast<float>(w) / scale, static_cast<float>(h) / scale});
            key = std::move(want);
        };
        Surface& s = second ? t.back : t.front;
        prepare(s, second ? t.back_key : t.front_key, face);
        if (t.flip >= 1 && !t.back_key.empty()) { t.back.resize(0, 0); t.back_key.clear(); }
        const float bright = (1 - 0.42f * edit_.value * (1 - lift)) * (1 - 0.45f * std::fabs(std::sin(flip))) * (1 - 0.35f * std::fabs(std::sin(swing)));
        const float ax = t.tilt_x.value + (second ? flip - 3.14159265f : flip), ay = t.tilt_y.value;
        const bool flat = std::fabs(ax) < 1e-3f && std::fabs(ay) < 1e-3f && std::fabs(swing) < 1e-3f && std::fabs(shrink - 1) < 1e-3f && bright > 0.995f && t.w.resting() && t.h.resting();
        if (flat) c.image(s, {r.x, r.y}, opacity);
        else if (std::fabs(swing) >= 1e-3f) c.project(s, turned(r, {slide, r.centre().y}, 0, swing, eye), opacity, bright);
        else c.project(s, turned(r, r.centre(), ax, ay, r.centre()), opacity, bright);
        if (id == open_app_) { // the opening tile grows into the app's first screen
            const float grow = ease_in_out(staggered(leave, 0.18f, 0.57f));
            if (grow > 0) {
                const Rect full = mix(r, {0, 0, width_, height_}, grow);
                c.fill(full, mix(a.state == Attention::fresh ? kWhite : accent_, accent_, grow));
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
void Shell::draw_list(Canvas& c) {
    const float t = clamp01(page_.value);
    if (t <= 0) return;
    c.fill({0, 0, width_, height_}, kBlack.with_alpha(0.80f * t));
    const float x = (1 - page_.value) * width_;
    const float leave = open_app_ >= 0 && page_.target > 0.5f ? ease_in(staggered(opened_, 0, 0.4f)) : 0;
    const float dim = (1 - 0.92f * clamp01(jump_.value)) * (1 - leave);
    Canvas body = c.clipped({0, kListTop - 8, width_, height_ - kNav - kListTop + 8});
    int shown = 0;
    for (const Row& row : rows_) {
        const float y = kListTop + row.y - scroll_[1].offset;
        if (y > height_ || y < kListTop - kRow - 8) continue;
        const float trail = (1 - t) * static_cast<float>(std::min(shown++, 12)) * 16 - leave * 60; // later rows follow behind
        const Rect badge{20 + x + trail, y, 44, 44};
        if (row.app < 0) {
            body.outline(badge, 2, accent_.with_alpha(dim));
            const std::string letter(1, row.letter);
            const TextStyle s{25, Weight::regular, kWhite.with_alpha(dim)};
            font_.draw(body, letter, badge.centre().x - font_.width(letter, s) / 2, y + 31, s);
            continue;
        }
        const App& a = *app(row.app);
        body.fill(badge, accent_.with_alpha(dim));
        draw_icon(body, a.icon, badge.inset(9), kWhite.with_alpha(dim));
        const TextStyle s{24, Weight::light, kWhite.with_alpha(dim)};
        font_.draw(body, a.name, badge.right() + 14, y + (a.android ? 24.0f : 31.0f), s);
        if (a.android) font_.draw(body, "Android app", badge.right() + 14, y + 41, {15, Weight::regular, kGrey.with_alpha(dim)});
    }
    if (rows_.empty()) font_.draw(c, "No app is called “" + search_ + "”", 20 + x, kListTop + 30, {20, Weight::light, kWhite});
    const Rect field{20 + x, kStatus + 14, width_ - 40, 46};
    c.fill(field, kBlack.with_alpha(dim));
    c.outline(field, 2, kWhite.with_alpha(dim));
    draw_icon(c, Icon::search, {field.x + 10, field.y + 12, 22, 22}, kWhite.with_alpha(dim), 4);
    font_.draw(c, search_.empty() ? "Type to find an app" : search_, field.x + 42, field.y + 30, {19, Weight::regular, (search_.empty() ? kGrey : kWhite).with_alpha(dim)});
    if (jump_.value > 0.01f) {
        for (int i = 0; i < 26; ++i) {
            const float in = ease_out(staggered(clamp01(jump_.value), static_cast<float>(i / 4) * 0.07f, 0.5f));
            if (in <= 0.02f) continue;
            const bool used = std::ranges::any_of(rows_, [i](const Row& r) { return r.app < 0 && r.letter == 'A' + i; });
            const Rect r = letter_rect(i);
            const float half = r.h / 2 * in;
            const Rect box{r.x + x, r.centre().y - half, r.w, 2 * half}; // opening like a shutter
            c.fill(box, used ? accent_ : rgb(0x1c1c21));
            Canvas inside = c.clipped(box);
            const std::string letter(1, static_cast<char>('A' + i));
            const TextStyle s{40, Weight::light, used ? kWhite : rgb(0x77777f)};
            font_.draw(inside, letter, r.centre().x + x - font_.width(letter, s) / 2, r.centre().y + 14, s);
        }
    }
}
void Shell::draw_app(Canvas& c) {
    if (open_app_ < 0 || opened_ <= 0) return;
    const App& a = *app(open_app_);
    if (page_.target > 0.5f || !grid_.find(open_app_)) { // opened from the list
        const float grow = ease_out(staggered(opened_, 0.15f, 0.55f));
        const Rect full{width_ * (1 - grow), 0, width_, height_};
        c.fill(full, accent_);
        draw_icon(c, a.icon, {full.centre().x - 48, full.centre().y - 48, 96, 96}, kWhite);
    }
    const float t = ease_out(staggered(opened_, 0.72f, 0.28f));
    if (t <= 0) return;
    c.fill({0, 0, width_, height_}, kBlack.with_alpha(t));
    const float x = 20 + (1 - t) * 70;
    font_.draw(c, a.name, x, kStatus + 78, {60, Weight::thin, kWhite.with_alpha(t), -1});
    const TextStyle s{19, Weight::regular, kGrey.with_alpha(t)};
    float y = kStatus + 126;
    for (const auto& line : font_.wrap("This app is not built yet. The page is here to show how one opens and closes.", width_ - 40, 4, s)) { font_.draw(c, line, x, y, s); y += 26; }
}
void Shell::draw_bars(Canvas& c) {
    c.fill({0, 0, width_, kStatus}, kBlack.with_alpha(0.74f));
    font_.draw(c, clock_, 16, 24, {15, Weight::semibold, kWhite});
    const TextStyle s{15, Weight::regular, kWhite};
    font_.draw(c, "Preview", width_ - 16 - font_.width("Preview", s), 24, s);
    c.fill({0, height_ - kNav, width_, kNav}, kBlack);
    const float y = height_ - kNav / 2, third = width_ / 3;
    draw_icon(c, Icon::back, {third / 2 - 12, y - 12, 24, 24}, kWhite, 4);
    c.outline({third * 1.5f - 12, y - 12, 24, 24}, 7, kWhite);
    draw_icon(c, Icon::list, {third * 2.5f - 12, y - 12, 24, 24}, kWhite, 4);
}
void Shell::draw_lock(Canvas& c) {
    if (unlock_.value >= 0.999f) return;
    const float up = unlock_.value * height_;
    c.image(wallpaper_, {0, -up});
    const Canvas moved = c.moved(0, -up - unlock_.value * 60); // the text leaves a little faster
    Canvas text = moved;
    text.gradient({0, height_ * 0.45f, width_, height_ * 0.3f}, kBlack.with_alpha(0), kBlack.with_alpha(0.62f));
    text.fill({0, height_ * 0.75f, width_, height_ * 0.32f}, kBlack.with_alpha(0.62f));
    font_.draw(text, clock_, 20, height_ - 190, {128, Weight::thin, kWhite, -4});
    font_.draw(text, date_, 24, height_ - 142, {28, Weight::light, kWhite});
    float x = 24;
    for (const App& a : apps_) {
        if (a.count <= 0) continue;
        draw_icon(text, a.icon, {x, height_ - 84, 26, 26}, kWhite);
        x = font_.draw(text, std::to_string(a.count), x + 34, height_ - 63, {21, Weight::regular, kWhite}) + 24;
    }
    const float hint = reduce_motion_ ? 0 : 3 * std::sin(now_ * 2.4f);
    const TextStyle s{17, Weight::regular, kWhite};
    font_.draw(text, "Swipe up", width_ - 24 - font_.width("Swipe up", s), height_ - 64 + hint, s);
}
void Shell::draw(Surface& target, float scale) {
    const int w = static_cast<int>(std::lround(width_ * scale)), h = static_cast<int>(std::lround(height_ * scale));
    if (target.width() != w || target.height() != h) target.resize(w, h);
    Canvas c(target, scale);
    if (wallpaper_visible()) {
        const bool still = reduce_motion_ || battery_saver_;
        const WallpaperState s{scene_, hour_, reduce_motion_ ? 5.0f : battery_saver_ ? still_time_ : now_, page_.value * 90, -scroll_[0].offset * 0.12f};
        const float key = s.shift * 7 + s.rise + s.hour * 1000;
        if (wallpaper_.width() != w || wallpaper_.height() != h || key != wallpaper_key_ || (!still && now_ - wallpaper_time_ >= kWallpaperEvery * 0.98f)) {
            if (wallpaper_.width() != w || wallpaper_.height() != h) wallpaper_.resize(w, h);
            Canvas paint(wallpaper_, scale);
            draw_wallpaper(paint, {0, 0, width_, height_}, s);
            if (scene_fade_ < 1 && old_wallpaper_.width() == w && old_wallpaper_.height() == h) paint.image(old_wallpaper_, {0, 0}, 1 - ease_in_out(scene_fade_));
            wallpaper_key_ = key;
            wallpaper_time_ = now_;
        }
        if (unlock_.value > 0) {
            c.image(wallpaper_, {0, 0});
            c.fill({0, 0, width_, height_}, kBlack.with_alpha(0.12f + 0.35f * clamp01(edit_.value)));
            draw_start(c, scale);
            draw_list(c);
        }
    }
    draw_app(c);
    if (unlock_.value > 0) draw_bars(c);
    draw_lock(c);
}
std::vector<Element> Shell::elements() const {
    std::vector<Element> all;
    if (view() == View::lock) { all.push_back({"Unlock", {0, 0, width_, height_}}); return all; }
    const float third = width_ / 3, y = height_ - kNav;
    all.push_back({"Back", {0, y, third, kNav}});
    all.push_back({"Start", {third, y, third, kNav}});
    all.push_back({"All apps", {2 * third, y, third, kNav}});
    if (view() == View::start) {
        if (editing() && selected_ >= 0) { all.push_back({"Change size", resize_button()}); all.push_back({"Unpin", unpin_button()}); }
        for (const Placement& p : grid_.tiles()) {
            const App& a = *app(p.id);
            std::string name = a.name;
            if (a.state == Attention::stopped) name += ", stopped";
            else if (a.count > 0) name += ", " + std::to_string(a.count) + " new";
            else if (a.state == Attention::fresh) name += ", new";
            all.push_back({std::move(name), tile_rect(p.id)});
        }
    } else if (view() == View::list) {
        if (jump_.target > 0) for (int i = 0; i < 26; ++i) all.push_back({std::string("Jump to ") + static_cast<char>('A' + i), letter_rect(i)});
        else for (const Row& r : rows_) {
            const Rect area{20, kListTop + r.y - scroll_[1].offset, width_ - 40, 44};
            all.push_back({r.app < 0 ? std::string("Letters, ") + r.letter : app(r.app)->name, area});
        }
    }
    return all;
}
} // namespace parama::start
