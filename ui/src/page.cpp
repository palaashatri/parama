#include "parama/ui/page.hpp"
namespace parama::ui {
namespace {
constexpr float kHold = 0.45f, kSlop = 9;
}
Page::Page() { turn_.stiffness = 260; turn_.damping = 30; }
void Page::attach(Font& font, Device& device) { font_ = &font; device_ = &device; }
std::vector<Spot> Page::layout(Canvas* canvas, Rect area) {
    std::vector<Spot> spots;
    if (!font_ || !device_) return spots;
    area_ = area;
    count_ = 1;
    swipe_ = {};
    Frame frame(canvas, *font_, *device_, spots);
    Frame inside = frame.clipped(area);
    build(inside, area);
    return spots;
}
void Page::draw(Canvas& canvas, Rect area) { layout(&canvas, area); }
std::vector<Element> Page::elements(Rect area) {
    std::vector<Element> all;
    for (Spot& s : layout(nullptr, area)) all.push_back({std::move(s.name), s.area});
    return all;
}
void Page::show_page(int page) {
    page = std::clamp(page, 0, kPages - 1);
    if (page == current_) return;
    turn_.value = page > current_ ? 1.0f : -1.0f;
    turn_.velocity = 0;
    turn_.target = 0;
    current_ = page;
}
void Page::pointer_down(Vec2 at, Rect area) {
    if (gesture_ != Gesture::none) return;
    layout(nullptr, area); // what is under the finger now: headings, swipes
    start_ = at_ = at;
    pressed_ = since_ = speed_x_ = speed_y_ = 0;
    gesture_ = Gesture::undecided;
    Scroller& s = scroll_[current_];
    if (std::fabs(s.velocity) > 30) pressed_ = -1e6f; // this touch only catches the moving list
    s.velocity = 0;
    s.held = true;
}
void Page::pointer_move(Vec2 at) {
    if (gesture_ == Gesture::none || gesture_ == Gesture::held) return;
    const Vec2 step = at - at_, total = at - start_;
    const float dt = std::max(since_, 1.0f / 240);
    speed_x_ = mix(speed_x_, step.x / dt, 0.45f);
    speed_y_ = mix(speed_y_, step.y / dt, 0.45f);
    since_ = 0;
    at_ = at;
    if (gesture_ == Gesture::undecided && std::hypot(total.x, total.y) > kSlop)
        gesture_ = (count_ > 1 || swipe_) && std::fabs(total.x) > std::fabs(total.y) * 1.2f ? Gesture::turn : Gesture::scroll;
    if (gesture_ == Gesture::scroll) scroll_[current_].drag(-step.y);
}
void Page::pointer_up() {
    const Gesture g = gesture_;
    gesture_ = Gesture::none;
    for (Scroller& s : scroll_) s.held = false;
    if (since_ > 0.09f) speed_x_ = speed_y_ = 0;
    if (g == Gesture::scroll) scroll_[current_].velocity = std::clamp(-speed_y_, -5200.0f, 5200.0f);
    if (g == Gesture::turn) {
        const float travel = at_.x - start_.x;
        if (std::fabs(speed_x_) > 260 || std::fabs(travel) > area_.w * 0.3f) {
            const int step = (std::fabs(speed_x_) > 260 ? speed_x_ : travel) < 0 ? 1 : -1;
            if (swipe_) {
                const auto swipe = swipe_; // the call lays the screen out again
                swipe(step);
            } else {
                current_ = (current_ + step + count_) % count_;
                turn_.value = static_cast<float>(step);
                turn_.velocity = turn_.target = 0;
            }
        }
    }
    if (g == Gesture::undecided && pressed_ >= 0) {
        const std::vector<Spot> spots = layout(nullptr, area_);
        if (const Spot* s = spot_at(spots, at_); s && s->tap) s->tap();
    }
}
void Page::pointer_cancel() {
    gesture_ = Gesture::none;
    for (Scroller& s : scroll_) s.held = false;
}
void Page::advance(float seconds) {
    const float dt = std::clamp(seconds, 0.0f, 0.25f);
    tick(dt);
    if (gesture_ != Gesture::none) {
        since_ += dt;
        const bool waiting = pressed_ >= 0 && pressed_ < kHold;
        pressed_ += dt;
        if (gesture_ == Gesture::undecided && waiting && pressed_ >= kHold) {
            const std::vector<Spot> spots = layout(nullptr, area_);
            if (const Spot* s = spot_at(spots, at_); s && s->hold) {
                gesture_ = Gesture::held;
                for (Scroller& scroller : scroll_) scroller.held = false;
                s->hold();
            }
        }
    }
    if (device_ && device_->reduce_motion) turn_.jump(0);
    else turn_.step(dt);
    for (Scroller& s : scroll_) s.step(dt);
}
bool Page::moving() const {
    if (gesture_ != Gesture::none || !turn_.resting()) return true;
    for (const Scroller& s : scroll_) if (!s.resting()) return true;
    return false;
}
void Page::header(Frame& f, Rect area, std::string_view app, std::initializer_list<std::string_view> pages) {
    f.text(app, area.x + 20, area.y + 22, {16, Weight::semibold, rgb(0xffffff)});
    if (pages.size() == 0) return;
    count_ = std::min(static_cast<int>(pages.size()), kPages);
    current_ = std::min(current_, count_ - 1);
    const TextStyle large{58, Weight::thin, rgb(0xffffff), -1};
    float x = area.x + 20 + turn_.value * area.w * 0.45f;
    for (int i = 0; i < count_; ++i) {
        const int which = (current_ + i) % count_;
        const std::string title(pages.begin()[which]);
        TextStyle style = large;
        if (i > 0) style.color = rgb(0x8C8C96);
        const float w = f.width(title, style);
        f.text(title, x, area.y + 76, style);
        if (count_ > 1) f.spot(title, {x, area.y + 27, w, 64}, [this, which] { show_page(which); });
        x += w + 22;
    }
}
void Page::commands(Frame& f, Rect area, std::initializer_list<Command> all) {
    const Rect bar{area.x, area.bottom() - kCommands, area.w, kCommands};
    f.fill(bar, rgb(0x1C1C21));
    const float each = std::min(98.0f, bar.w / static_cast<float>(all.size()));
    const float left = bar.x + (bar.w - each * static_cast<float>(all.size())) / 2;
    float x = all.size() < 4 ? bar.x : left;
    const float w = all.size() < 4 ? bar.w / static_cast<float>(all.size()) : each;
    for (const Command& c : all) {
        const float centre = x + w / 2;
        f.icon(c.icon, {centre - 11, bar.y + 9, 22, 22}, rgb(0xffffff), 3.4f);
        f.text_centre(c.label, centre, bar.y + 50, {14, Weight::regular, rgb(0xffffff)});
        f.spot(std::string(c.name.empty() ? c.label : c.name), {x, bar.y, w, bar.h}, c.run);
        x += w;
    }
}
Frame Page::scrolled(Frame& f, Rect view, float content_height) {
    Scroller& s = scroll_[current_];
    s.limit = std::max(0.0f, content_height - view.h);
    if (to_end_) { s.offset = s.limit; s.velocity = 0; to_end_ = false; }
    if (s.resting()) s.offset = std::min(s.offset, s.limit);
    return f.clipped(view).moved(turn_.value * view.w * 0.6f, -s.offset);
}
void Page::scroll_to_top() { to_end_ = false; for (Scroller& s : scroll_) { s.offset = 0; s.velocity = 0; } }
void Page::scroll_to_end() { to_end_ = true; }
} // namespace parama::ui
