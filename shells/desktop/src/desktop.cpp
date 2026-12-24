#include <algorithm>
#include <cmath>
#include <limits>
#include "parama/desktop/desktop.hpp"
#include "parama/start/face.hpp"
#include "parama/start/wallpaper.hpp"
namespace parama::desktop {
using namespace ui;
namespace {
constexpr Color kWhite = rgb(0xffffff), kBlack = rgb(0x000000), kGrey = rgb(0xA9A9B2), kFrame = rgb(0x2A2A31), kIdle = rgb(0x8C8C96);
constexpr float kButton = 46, kGrip = 16, kSlop = 6, kTaskGap = 4, kTaskX = 68, kNarrow = 58;
constexpr float kMenuWidth = 740, kMenuHeight = 600, kRowHeight = 37, kRows = 107, kTileX = 324, kTileCell = 91.5f, kTileRow = 84, kTileGap = 10;
constexpr float kTurnEvery = 3;
} // namespace

struct Desktop::Window {
    int app = 0;
    Rect at, restored;
    bool minimised = false, maximised = false, closing = false;
    Spring shown; // 1 = there, 0 = gone
    Surface shot; // used only while it is appearing or leaving
    Icon icon = Icon::files;
};

Desktop::Desktop(Font& font, start::Session& session, float width, float height) : font_(font), session_(session), width_(width), height_(height) {
    menu_.stiffness = 360;
    menu_.damping = 36;
    session_.attach(font);
    seen_ = session_.changes();
}
Desktop::~Desktop() = default;

// ---------------------------------------------------------------- windows
Desktop::Window* Desktop::find(int app) {
    for (auto& w : windows_) if (w->app == app && !w->closing) return w.get();
    return nullptr;
}
const Desktop::Window* Desktop::find(int app) const { return const_cast<Desktop*>(this)->find(app); }
const Desktop::Window* Desktop::top() const {
    for (auto it = windows_.rbegin(); it != windows_.rend(); ++it)
        if (!(*it)->closing && !(*it)->minimised) return it->get();
    return nullptr;
}
Rect Desktop::place(const Window& w) const { return w.maximised ? Rect{0, 0, width_, height_ - kBar} : w.at; }
void Desktop::clamp(Rect& r) const {
    r.w = std::min(r.w, width_);
    r.h = std::min(r.h, height_ - kBar);
    // The title bar stays where it can be taken hold of.
    r.x = std::clamp(r.x, std::min(0.0f, 120 - r.w), std::max(0.0f, width_ - 120));
    r.y = std::clamp(r.y, 0.0f, std::max(0.0f, height_ - kBar - kTitle));
}
void Desktop::focus(int app) {
    const auto it = std::ranges::find_if(windows_, [app](const auto& w) { return w->app == app && !w->closing; });
    if (it != windows_.end()) std::rotate(it, it + 1, windows_.end());
}
void Desktop::open(int app) { open(app, {}); }
void Desktop::open(int app, Rect frame) {
    const start::App* a = session_.app(app);
    if (!a || session_.locked) return;
    const bool still = session_.device.reduce_motion;
    session_.open(app);
    Window* w = find(app);
    if (!w) {
        if (frame.w <= 0 || frame.h <= 0) {
            const Page* page = session_.program(app);
            const Vec2 size = page ? page->window_size() : Vec2{390, 600};
            const float step = static_cast<float>(cascade_++ % 8) * 32;
            frame = {90 + step, 40 + step, size.x + 2 * kEdge * 1, size.y + kTitle + 2 * kEdge};
        }
        auto fresh = std::make_unique<Window>();
        fresh->app = app;
        fresh->icon = a->icon;
        fresh->at = frame;
        clamp(fresh->at);
        fresh->shown.stiffness = 340;
        fresh->shown.damping = 34;
        if (still) fresh->shown.jump(1); else fresh->shown.target = 1;
        w = fresh.get();
        windows_.push_back(std::move(fresh));
        taskbar_.push_back(app);
    } else if (w->minimised) {
        w->minimised = false;
        if (still) w->shown.jump(1); else w->shown.target = 1;
    }
    focus(app);
    set_menu(false);
    focus_ = -1;
}
void Desktop::adopt() {
    sync();
    // Oldest first, so that the app used last ends up on top.
    const std::vector<int> running = session_.running();
    for (auto it = running.rbegin(); it != running.rend(); ++it) {
        if (find(*it)) focus(*it);
        else open(*it);
    }
}
void Desktop::remove(int app, bool animate) {
    const auto it = std::ranges::find_if(windows_, [app](const auto& w) { return w->app == app && !w->closing; });
    if (it == windows_.end()) return;
    Window& w = **it;
    std::erase(taskbar_, app);
    if (held_ == app) {
        if (gesture_ == Gesture::content) if (Page* page = session_.program(app)) page->pointer_cancel();
        if (gesture_ != Gesture::none) gesture_ = Gesture::ignored;
        held_ = -1;
    }
    if (animate && !session_.device.reduce_motion && !w.minimised) {
        w.closing = true;
        w.shown.target = 0;
    } else windows_.erase(it);
    focus_ = -1;
}
void Desktop::close(int app) {
    if (!find(app)) return;
    remove(app, true);
    session_.stop(app);
    sync();
}
void Desktop::minimise(int app) {
    Window* w = find(app);
    if (!w || w->minimised) return;
    if (held_ == app && gesture_ == Gesture::content) {
        if (Page* page = session_.program(app)) page->pointer_cancel();
        gesture_ = Gesture::ignored;
    }
    w->minimised = true;
    if (session_.device.reduce_motion) w->shown.jump(0); else w->shown.target = 0;
    focus_ = -1;
}
void Desktop::maximise(int app) {
    Window* w = find(app);
    if (!w) return;
    if (w->maximised) w->at = w->restored;
    else w->restored = w->at;
    w->maximised = !w->maximised;
}
std::vector<int> Desktop::windows() const {
    std::vector<int> all;
    for (const auto& w : windows_) if (!w->closing) all.push_back(w->app);
    return all;
}
int Desktop::focused() const { const Window* w = top(); return w ? w->app : -1; }
Rect Desktop::frame(int app) const { const Window* w = find(app); return w ? place(*w) : Rect{}; }
bool Desktop::minimised(int app) const { const Window* w = find(app); return w && w->minimised; }
bool Desktop::maximised(int app) const { const Window* w = find(app); return w && w->maximised; }

// ---------------------------------------------------------------- the session
void Desktop::sync() {
    if (session_.locked) { // nothing on the monitor can be touched or read
        if (gesture_ == Gesture::content) if (Page* page = session_.program(held_)) page->pointer_cancel();
        if (gesture_ != Gesture::none) gesture_ = Gesture::ignored;
        list_.held = false;
        if (menu() || menu_.value > 0) { set_menu(false); menu_.jump(0); }
        focus_ = -1;
    }
    if (const int wanted = session_.take_request(); wanted >= 0) open(wanted);
    if (seen_ == session_.changes()) return;
    seen_ = session_.changes();
    std::vector<std::pair<int, bool>> gone;
    for (const auto& w : windows_) {
        if (w->closing) continue;
        const start::App* a = session_.app(w->app);
        // Stopped by itself or uninstalled: at once. Ended on purpose: it leaves.
        if (!a || a->state == start::Attention::stopped) gone.emplace_back(w->app, false);
        else if (std::ranges::find(session_.running(), w->app) == session_.running().end()) gone.emplace_back(w->app, true);
    }
    for (const auto& [app, animate] : gone) remove(app, animate);
    std::vector<int> missing;
    for (const start::Placement& p : grid_.tiles()) if (!session_.app(p.id)) missing.push_back(p.id);
    for (const int id : missing) grid_.remove(id);
}

// ---------------------------------------------------------------- Start menu
void Desktop::set_menu(bool open) {
    if (open && session_.locked) return;
    menu_.target = open ? 1.0f : 0.0f;
    if (session_.device.reduce_motion) menu_.jump(menu_.target);
    search_.clear();
    list_.offset = list_.velocity = 0;
    list_.held = false;
    focus_ = -1;
    if (open) turned_ = now_;
}
void Desktop::pin(int app, start::Size size) { if (session_.app(app)) grid_.add(app, size); }
Rect Desktop::menu_area() const {
    const float h = std::min(kMenuHeight, height_ - kBar);
    return {0, height_ - kBar - h, std::min(kMenuWidth, width_), h};
}
void Desktop::menu_screen(Frame& f) {
    const Rect panel = menu_area();
    const bool live = menu();
    f.fill(panel, kBlack);
    f.spot("", panel); // touches between things go nowhere
    Frame inside = f.clipped(panel);
    inside.text("Find an app, setting or file", 20, panel.y + 34, {16, Weight::semibold, kWhite});
    const Rect field{20, panel.y + 51, 280, 44};
    inside.fill(field, kBlack);
    inside.outline(field, 2, kWhite);
    const float end = inside.text(search_, field.x + 12, field.y + 28, {18, Weight::regular, kWhite});
    if (!search_.empty()) inside.fill({end + 2, field.y + 11, 2, 22}, kWhite);
    if (live) inside.spot("Search field", field);
    // The apps, or what was found.
    std::vector<start::Found> rows;
    if (search_.empty()) for (const start::App& a : session_.apps()) rows.push_back({a.id});
    else rows = session_.search(search_);
    const Rect view{0, panel.y + 101, std::min(310.0f, panel.w), std::max(0.0f, panel.h - 111)};
    Frame list = inside.clipped(view);
    float y = panel.y + kRows - list_.offset;
    for (const start::Found& found : rows) {
        const start::App* a = session_.app(found.app);
        if (!a) continue;
        const bool thing = !found.thing.empty();
        list.icon(a->icon, {30, y + 6, 24, 24}, kWhite);
        const std::string note = thing ? "in " + a->name : a->android ? "Android app" : "";
        const TextStyle small{15, Weight::regular, kGrey};
        const float room = 290 - 68 - (note.empty() ? 0 : list.width(note, small) + 10);
        const auto lines = list.wrap(thing ? found.thing : a->name, room, 1, {18, Weight::light, kWhite});
        if (!lines.empty()) list.text(lines[0], 68, y + 24, {18, Weight::light, kWhite});
        if (!note.empty()) list.text_right(note, 290, y + 23, small);
        std::string name = thing ? found.thing + ", in " + a->name : a->android ? a->name + ", Android app" : a->name;
        if (live) list.spot(std::move(name), {20, y, 280, kRowHeight}, [this, id = a->id, what = found.thing] {
            open(id);
            if (Page* page = session_.program(id); page && !what.empty()) page->show(what);
        });
        y += kRowHeight;
    }
    if (rows.empty()) list.text("Nothing is called “" + search_ + "”", 20, panel.y + kRows + 24, {18, Weight::regular, kGrey});
    // The tiles.
    const float row_pitch = kTileRow + kTileGap;
    for (const start::Placement& p : grid_.tiles()) {
        const start::App* a = session_.app(p.id);
        if (!a || panel.w < kMenuWidth) continue;
        const start::Cells c = start::cells(p.size);
        const Rect r{kTileX + static_cast<float>(p.column) * (kTileCell + kTileGap), panel.y + 20 + static_cast<float>(p.row) * row_pitch - list_.offset,
                     static_cast<float>(c.w) * (kTileCell + kTileGap) - kTileGap, static_cast<float>(c.h) * row_pitch - kTileGap};
        std::size_t face = 0;
        for (const auto& [id, side] : faces_) if (id == p.id) face = side % a->faces.size();
        if (Canvas* canvas = inside.canvas()) start::draw_face(*canvas, font_, session_.device, *a, face, p.size, r, true);
        if (live) inside.spot(a->name + " tile", r, [this, id = a->id] { open(id); });
    }
    const float listed = kRows + static_cast<float>(rows.size()) * kRowHeight + 10;
    const float tiled = panel.w < kMenuWidth ? 0 : 20 + static_cast<float>(grid_.rows()) * row_pitch;
    list_.limit = std::max({0.0f, listed - panel.h, tiled - panel.h});
    list_.offset = std::min(list_.offset, list_.limit);
}

// ---------------------------------------------------------------- taskbar
float Desktop::right_side(Canvas* canvas) const {
    const Device& d = session_.device;
    float right = width_ - 20;
    auto put = [&](std::string_view text, Weight weight) {
        const TextStyle s{17 * d.text_scale, weight, kWhite};
        right -= font_.width(text, s);
        if (canvas) font_.draw(*canvas, text, right, height_ - 21, s);
        right -= 22;
    };
    put(d.clock, Weight::semibold);
    put(std::to_string(d.battery) + "%", Weight::regular);
    if (d.flight) put("Flight mode", Weight::regular);
    else if (d.wifi) put("Wi-Fi", Weight::regular);
    put("Phone screen on", Weight::regular);
    return right + 22;
}
Rect Desktop::task_area(std::size_t index) const {
    std::vector<float> widths;
    float total = 0;
    for (const int id : taskbar_) {
        const start::App* a = session_.app(id);
        widths.push_back(18 + 22 + 10 + (a ? font_.width(a->name, {17 * session_.device.text_scale, Weight::regular, kWhite}) : 0) + 18);
        total += widths.back() + kTaskGap;
    }
    const float room = std::max(0.0f, right_side(nullptr) - kTaskX - 20);
    if (total > room) { // names go first, then every button narrows alike
        const float each = std::min(kNarrow, room / static_cast<float>(taskbar_.size()) - kTaskGap);
        for (float& w : widths) w = std::max(8.0f, each);
    }
    float x = kTaskX;
    for (std::size_t i = 0; i < index && i < widths.size(); ++i) x += widths[i] + kTaskGap;
    return {x, height_ - kBar, index < widths.size() ? widths[index] : 0, kBar};
}
void Desktop::taskbar(Frame& f) {
    const Device& d = session_.device;
    const float y = height_ - kBar;
    f.fill({0, y, width_, kBar}, kBlack);
    if (menu()) f.fill({0, y, 64, kBar}, d.accent);
    if (Canvas* c = f.canvas()) {
        c->outline({20, y + 14, 24, 24}, 7, kWhite);
        right_side(c);
    }
    f.spot("Start", {0, y, 64, kBar}, [this] { set_menu(!menu()); });
    const int current = focused();
    for (std::size_t i = 0; i < taskbar_.size(); ++i) {
        const int id = taskbar_[i];
        const start::App* a = session_.app(id);
        if (!a) continue;
        const Rect r = task_area(i);
        const bool mine = id == current, down = minimised(id);
        if (mine) f.fill({r.x, r.y, r.w, kBar - 4}, kFrame);
        f.fill({r.x, height_ - 4, r.w, 4}, mine ? d.accent : kIdle);
        const bool named = r.w > kNarrow + 1;
        const float icon = std::min(22.0f, r.w);
        f.icon(a->icon, {named ? r.x + 18 : r.centre().x - icon / 2, y + 13, icon, icon}, kWhite);
        if (named) f.text(a->name, r.x + 50, height_ - 21, {17, Weight::regular, kWhite});
        f.spot(a->name + (down ? ", minimised" : mine ? ", current window" : ", open window"), r, [this, id] {
            if (minimised(id)) open(id);
            else if (focused() == id) minimise(id);
            else focus(id);
        });
    }
}

// ---------------------------------------------------------------- window frames
void Desktop::chrome(Frame& f, Window& w, bool current) {
    const start::App* a = session_.app(w.app);
    if (!a) return;
    const Rect r = place(w);
    const Rect bar{r.x + kEdge, r.y + kEdge, r.w - 2 * kEdge, kTitle};
    f.fill(bar, current ? session_.device.accent : kFrame);
    f.icon(a->icon, {r.x + 14, r.y + 12, 20, 20}, kWhite);
    const float room = r.w - 44 - 3 * kButton - 8;
    const auto lines = f.wrap(a->name, std::max(0.0f, room), 1, {17, Weight::regular, kWhite});
    if (!lines.empty()) f.text(lines[0], r.x + 44, r.y + 28, {17, Weight::regular, kWhite});
    f.spot(a->name + " window", bar, [this, id = w.app] { focus(id); });
    float x = r.right() - kEdge - 3 * kButton;
    const int id = w.app;
    auto button = [&](Icon icon, std::string name, std::function<void()> run) {
        const Rect area{x, r.y + kEdge, kButton, kTitle};
        f.icon(icon, {area.centre().x - 8, area.centre().y - 8, 16, 16}, kWhite, 4);
        f.spot(std::move(name), area, std::move(run));
        x += kButton;
    };
    button(Icon::minimise, "Minimise " + a->name, [this, id] { minimise(id); });
    button(Icon::maximise, (w.maximised ? "Restore " : "Maximise ") + a->name, [this, id] { maximise(id); });
    button(Icon::close, "Close " + a->name, [this, id] { close(id); });
    if (!w.maximised) f.spot("Resize " + a->name, {r.right() - kGrip, r.bottom() - kGrip, kGrip, kGrip});
}
void Desktop::draw_window(Canvas& c, Font& font, Window& w, bool current) {
    const Rect r = place(w);
    const Color colour = current ? session_.device.accent : kFrame;
    c.fill(r, colour);
    const Rect content{r.x + kEdge, r.y + kTitle + kEdge, r.w - 2 * kEdge, r.h - kTitle - 2 * kEdge};
    c.fill(content, kBlack);
    const start::App* a = w.closing ? nullptr : session_.app(w.app);
    if (!a) { // on its way out: only its frame and sign
        draw_icon(c, w.icon, {content.centre().x - 32, content.centre().y - 32, 64, 64}, kWhite);
        return;
    }
    Canvas inside = c.clipped(content);
    if (Page* page = session_.program(w.app)) page->draw(inside, content);
    else {
        const float scale = session_.device.text_scale;
        font.draw(inside, a->name, content.x + 20, content.y + 56, {44 * scale, Weight::thin, kWhite, -1});
        const TextStyle said{18 * scale, Weight::regular, kGrey};
        float y = content.y + 96;
        for (const auto& line : font.wrap("This app is not built yet.", content.w - 40, 3, said)) {
            font.draw(inside, line, content.x + 20, y, said);
            y += 25 * scale;
        }
    }
    std::vector<Spot> spots;
    Frame f(&c, font, session_.device, spots);
    chrome(f, w, current);
}

// ---------------------------------------------------------------- input
void Desktop::press_spots(std::vector<Spot>& spots, Vec2 at) {
    if (const Spot* s = spot_at(spots, at); s && s->tap) s->tap();
}
void Desktop::pointer_down(Vec2 at) {
    sync();
    if (session_.locked || gesture_ != Gesture::none) return; // one pointer
    start_ = at_ = at;
    held_ = -1;
    focus_ = -1;
    gesture_ = Gesture::press;
    if (at.y >= height_ - kBar) return;
    if (menu()) {
        if (menu_area().contains(at)) return;
        set_menu(false);
    }
    for (auto it = windows_.rbegin(); it != windows_.rend(); ++it) {
        Window& w = **it;
        if (w.closing || w.minimised || !place(w).contains(at)) continue;
        const int id = w.app;
        const Rect r = place(w);
        focus(id);
        held_ = id;
        if (!w.maximised && at.x >= r.right() - kGrip && at.y >= r.bottom() - kGrip) {
            gesture_ = Gesture::resize;
            from_ = r;
        } else if (at.y < r.y + kEdge + kTitle) {
            if (at.x >= r.right() - kEdge - 3 * kButton) return; // one of the three buttons
            if (last_title_app_ == id && now_ - last_title_ < 0.4f) {
                last_title_ = -1;
                maximise(id);
                gesture_ = Gesture::ignored;
            } else {
                last_title_ = now_;
                last_title_app_ = id;
                gesture_ = Gesture::move;
                from_ = r;
            }
        } else if (Page* page = session_.program(id)) {
            gesture_ = Gesture::content;
            page->pointer_down(at, {r.x + kEdge, r.y + kTitle + kEdge, r.w - 2 * kEdge, r.h - kTitle - 2 * kEdge});
            sync();
        } else gesture_ = Gesture::ignored;
        return;
    }
    gesture_ = Gesture::ignored;
}
void Desktop::pointer_move(Vec2 at) {
    if (gesture_ == Gesture::none) return;
    const Vec2 step = at - at_, total = at - start_;
    at_ = at;
    const bool far = std::hypot(total.x, total.y) > kSlop;
    Window* w = find(held_);
    switch (gesture_) {
    case Gesture::press:
        if (far) {
            if (menu() && menu_area().contains(start_) && start_.y < height_ - kBar) { gesture_ = Gesture::scroll; list_.held = true; }
            else gesture_ = Gesture::ignored;
        }
        break;
    case Gesture::scroll: list_.drag(-step.y); break;
    case Gesture::move:
        if (!w || !far) break;
        if (w->maximised) { // comes off the top at its own size, still under the pointer
            const float along = clamp01((start_.x - from_.x) / from_.w);
            w->maximised = false;
            w->at = w->restored;
            w->at.x = start_.x - w->at.w * along;
            w->at.y = from_.y;
            from_ = w->at;
        }
        w->at = {from_.x + total.x, from_.y + total.y, from_.w, from_.h};
        clamp(w->at);
        break;
    case Gesture::resize:
        if (!w) break;
        w->at.w = std::clamp(from_.w + total.x, kMinWidth, std::max(kMinWidth, width_ - from_.x));
        w->at.h = std::clamp(from_.h + total.y, kMinHeight, std::max(kMinHeight, height_ - kBar - from_.y));
        break;
    case Gesture::content:
        if (Page* page = session_.program(held_)) page->pointer_move(at);
        break;
    default: break;
    }
}
void Desktop::pointer_up() {
    const Gesture g = gesture_;
    gesture_ = Gesture::none;
    list_.held = false;
    if (g == Gesture::content) {
        if (Page* page = session_.program(held_)) page->pointer_up();
    } else if (g == Gesture::press) {
        std::vector<Spot> spots;
        Frame f(nullptr, font_, session_.device, spots);
        if (at_.y >= height_ - kBar) taskbar(f);
        else if (menu() && menu_area().contains(at_)) menu_screen(f);
        else if (Window* w = find(held_)) chrome(f, *w, true);
        press_spots(spots, at_);
    }
    held_ = -1;
    sync();
}
void Desktop::pointer_cancel() {
    Window* w = find(held_);
    if ((gesture_ == Gesture::move || gesture_ == Gesture::resize) && w && !w->maximised) w->at = from_;
    if (gesture_ == Gesture::content) if (Page* page = session_.program(held_)) page->pointer_cancel();
    gesture_ = Gesture::none;
    list_.held = false;
    held_ = -1;
}
void Desktop::type(std::string_view text) {
    sync();
    if (session_.locked) return;
    if (menu()) {
        focus_ = -1;
        if (text == "\n") {
            if (search_.empty()) return;
            const auto found = session_.search(search_);
            if (found.empty()) return;
            const start::Found first = found.front();
            open(first.app);
            if (Page* page = session_.program(first.app); page && !first.thing.empty()) page->show(first.thing);
        } else if (search_.size() + text.size() <= 40) {
            search_ += text;
            list_.offset = 0;
        }
    } else if (const int id = focused(); id >= 0) {
        if (Page* page = session_.program(id)) page->type(text);
    }
    sync();
}
void Desktop::backspace() {
    sync();
    if (session_.locked) return;
    if (menu()) {
        while (search_.size() > 1 && (static_cast<unsigned char>(search_.back()) & 0xc0) == 0x80) search_.pop_back();
        if (!search_.empty()) search_.pop_back();
    } else if (const int id = focused(); id >= 0) {
        if (Page* page = session_.program(id)) page->backspace();
    }
    sync();
}
void Desktop::back() {
    sync();
    if (session_.locked) return;
    if (menu()) set_menu(false);
    else if (const int id = focused(); id >= 0) {
        if (Page* page = session_.program(id)) page->back();
    }
    focus_ = -1;
    sync();
}

// ---------------------------------------------------------------- keyboard highlight
std::vector<Element> Desktop::elements() const {
    // Laying things out without drawing records what can be touched; it changes
    // nothing the caller can see.
    Desktop& self = const_cast<Desktop&>(*this);
    std::vector<Spot> spots;
    Frame f(nullptr, font_, self.session_.device, spots);
    std::vector<Element> all;
    if (session_.locked) return all;
    if (menu()) self.menu_screen(f);
    else {
        for (auto& w : self.windows_) {
            if (w->closing || w->minimised) continue;
            const bool current = w->app == focused();
            self.chrome(f, *w, current);
            if (!current) continue;
            if (Page* page = self.session_.program(w->app)) {
                const Rect r = place(*w);
                for (Element& e : page->elements({r.x + kEdge, r.y + kTitle + kEdge, r.w - 2 * kEdge, r.h - kTitle - 2 * kEdge}))
                    all.push_back(std::move(e));
            }
        }
    }
    self.taskbar(f);
    for (Spot& s : spots) if (!s.name.empty()) all.push_back({std::move(s.name), s.area});
    return all;
}
std::vector<Element> Desktop::ordered() const {
    std::vector<Element> all = elements();
    std::ranges::stable_sort(all, [this](const Element& a, const Element& b) {
        const bool low_a = a.area.y >= height_ - kBar, low_b = b.area.y >= height_ - kBar;
        if (low_a != low_b) return low_b;
        if (std::fabs(a.area.y - b.area.y) > 4) return a.area.y < b.area.y;
        return a.area.x < b.area.x;
    });
    return all;
}
void Desktop::key(start::Key k) {
    sync();
    if (session_.locked) return;
    const auto all = ordered();
    const int count = static_cast<int>(all.size());
    if (k == start::Key::enter) {
        if (focus_ < 0 || focus_ >= count) { type("\n"); return; } // the key itself
        const Vec2 at = all[static_cast<std::size_t>(focus_)].area.centre();
        const int keep = focus_;
        const bool was = menu();
        pointer_cancel();
        last_title_ = -1;
        pointer_down(at);
        pointer_up();
        last_title_ = -1;
        focus_ = menu() == was ? keep : -1;
        return;
    }
    if (all.empty()) return;
    const int step = k == start::Key::down || k == start::Key::right ? 1 : -1;
    focus_ = focus_ < 0 ? (step > 0 ? 0 : count - 1) : (focus_ + step + count) % count;
}

// ---------------------------------------------------------------- time
void Desktop::advance(float seconds) {
    const float dt = std::clamp(seconds, 0.0f, 0.25f);
    const bool still = session_.device.reduce_motion;
    now_ += dt;
    sync();
    session_.advance(dt);
    sync();
    auto step = [&](Spring& s) { if (still) s.jump(s.target); else s.step(dt); };
    step(menu_);
    for (auto& w : windows_) step(w->shown);
    std::erase_if(windows_, [](const auto& w) { return w->closing && w->shown.value <= 0.02f; });
    list_.step(dt);
    // Tiles take turns showing their other side.
    if (menu() && !still && now_ - turned_ >= kTurnEvery) {
        turned_ = now_;
        const auto& tiles = grid_.tiles();
        for (std::size_t tries = 0; tries < tiles.size(); ++tries) {
            const start::Placement& p = tiles[turn_++ % tiles.size()];
            const start::App* a = session_.app(p.id);
            if (!a || p.size == start::Size::small || a->faces.size() < 2 || a->state == start::Attention::stopped) continue;
            const auto side = std::ranges::find(faces_, p.id, &std::pair<int, std::size_t>::first);
            if (side == faces_.end()) faces_.emplace_back(p.id, 1);
            else ++side->second;
            break;
        }
    }
}
bool Desktop::moving() const {
    if (session_.locked) return false;
    if (gesture_ != Gesture::none && gesture_ != Gesture::ignored) return true;
    if (!menu_.resting() || !list_.resting()) return true;
    for (const auto& w : windows_) {
        if (!w->shown.resting() || w->closing) return true;
        const Page* page = w->minimised ? nullptr : session_.program(w->app);
        if (page && page->moving()) return true;
    }
    return false;
}
float Desktop::next_frame_in() const {
    constexpr float never = std::numeric_limits<float>::infinity();
    const float fed = session_.device.sounding ? 0.05f : never; // sound is kept coming, seen or not
    if (session_.locked) return fed; // the phone says when it opens
    if (moving()) return 0;
    float soonest = fed;
    for (const auto& w : windows_)
        if (const Page* page = w->minimised ? nullptr : session_.program(w->app)) soonest = std::min(soonest, page->next_change());
    if (menu() && !session_.device.reduce_motion) soonest = std::min(soonest, std::max(1.0f / 60, turned_ + kTurnEvery - now_));
    return soonest;
}

// ---------------------------------------------------------------- drawing
void Desktop::draw(Surface& target, float scale) {
    sync();
    const int width = static_cast<int>(std::lround(width_ * scale)), height = static_cast<int>(std::lround(height_ * scale));
    if (target.width() != width || target.height() != height) target.resize(width, height);
    Canvas c(target, scale);
    const Device& d = session_.device;
    const int key = d.wallpaper * 1000 + static_cast<int>(d.hour * 4);
    if (wallpaper_.width() != width || wallpaper_.height() != height || wallpaper_key_ != key) {
        wallpaper_.resize(width, height);
        Canvas paint(wallpaper_, scale);
        const auto scene = static_cast<start::Scene>(std::clamp(d.wallpaper, 0, start::kScenes - 1));
        start::draw_wallpaper(paint, {0, 0, width_, height_}, {scene, d.hour, 5.0f, 0, 0});
        wallpaper_key_ = key;
    }
    c.image(wallpaper_, {0, 0});
    if (session_.locked) {
        const TextStyle time{96, Weight::thin, kWhite}, hint{18 * d.text_scale, Weight::regular, kWhite};
        const std::string_view text = "Locked. Unlock on the phone.";
        font_.draw(c, d.clock, (width_ - font_.width(d.clock, time)) / 2, height_ * 0.4f, time);
        font_.draw(c, text, (width_ - font_.width(text, hint)) / 2, height_ * 0.4f + 48, hint);
        return;
    }
    const int current = focused();
    for (auto& w : windows_) {
        const float shown = clamp01(w->shown.value);
        if (shown <= 0.01f) continue;
        const bool mine = w->app == current && !w->closing;
        const Rect r = place(*w);
        if (shown >= 1 && w->shown.resting()) {
            draw_window(c, font_, *w, mine);
            w->shot.resize(0, 0);
            continue;
        }
        // Appearing and closing grow and shrink in place; minimising goes to
        // and from its button on the taskbar.
        const int sw = std::max(1, static_cast<int>(std::lround(r.w * scale))), sh = std::max(1, static_cast<int>(std::lround(r.h * scale)));
        w->shot.resize(sw, sh);
        Canvas tile(w->shot, scale);
        Canvas moved = tile.moved(-r.x, -r.y);
        draw_window(moved, font_, *w, mine);
        Rect small{r.x + r.w * 0.04f, r.y + r.h * 0.04f, r.w * 0.92f, r.h * 0.92f};
        if (w->minimised) {
            const auto at = std::ranges::find(taskbar_, w->app);
            if (at != taskbar_.end()) small = task_area(static_cast<std::size_t>(at - taskbar_.begin()));
        }
        const Rect now = mix(small, r, ease_out(shown));
        c.project(w->shot, {{{now.x, now.y}, {now.right(), now.y}, {now.right(), now.bottom()}, {now.x, now.bottom()}}}, shown, 1);
    }
    std::vector<Spot> spots;
    Frame f(&c, font_, session_.device, spots);
    if (menu_.value > 0.001f) {
        const float off = (1 - menu_.value) * menu_area().h;
        Frame above = f.clipped({0, 0, width_, height_ - kBar});
        Frame slid = above.moved(0, off);
        menu_screen(slid);
    }
    taskbar(f);
    if (focus_ >= 0) {
        const auto all = ordered();
        if (focus_ < static_cast<int>(all.size())) {
            const Rect r = all[static_cast<std::size_t>(focus_)].area;
            c.outline(r, 3, kWhite);
            c.outline(r.inset(3), 1, kBlack);
        }
    }
}
} // namespace parama::desktop
