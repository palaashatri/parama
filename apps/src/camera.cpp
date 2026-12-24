#include <algorithm>
#include "parama/apps/organiser.hpp"
#include "parama/apps/media.hpp" // draw_surface
namespace parama::apps {
using namespace ui;
using policy::Permission;
namespace {
constexpr Color kWhite = rgb(0xffffff), kBlack = rgb(0x000000), kPanel = rgb(0x1C1C21);
constexpr float kUnseen = 1; // seconds off the screen before it lets go
}
bool Camera::allowed() {
    if (grant_ && policy_.use(*grant_, device().clock)) return true;
    grant_.reset();
    if (policy_.state(app_, Permission::camera) != policy::Answer::allowed) return false;
    grant_ = policy_.open(app_, Permission::camera, device().clock);
    return grant_.has_value();
}
void Camera::shoot() {
    if (!viewfinder_ || !allowed()) return;
    auto picture = std::make_shared<Surface>(kWidth, kHeight);
    viewfinder_->capture(*picture, time_);
    last_ = picture;
    if (taken_ < 100000) ++taken_;
    flash_ = device().reduce_motion ? 0.0f : 0.15f;
    if (save) save(std::move(picture));
}
void Camera::tick(float seconds) {
    time_ += seconds;
    seeing_ = std::max(0.0f, seeing_ - seconds);
    flash_ = std::max(0.0f, flash_ - seconds);
}
float Camera::next_change() const { return seeing_ > 0 ? 1.0f / 30 : std::numeric_limits<float>::infinity(); }
void Camera::crashed() {
    seeing_ = flash_ = 0;
    grant_.reset();
}
void Camera::build(Frame& f, Rect area) {
    f.fill(area, kBlack);
    const auto say = [&](const std::string& text) {
        float y = area.centre().y - 20;
        for (const std::string& part : f.wrap(text, area.w - 40, 4, {19, Weight::regular, kWhite})) {
            f.text_centre(part, area.centre().x, y, {19, Weight::regular, kWhite});
            y += 27;
        }
        f.spot(text, {area.x + 20, area.centre().y - 46, area.w - 40, y - area.centre().y + 46});
    };
    if (!viewfinder_) return say("No camera on this machine");
    if (!allowed()) {
        seeing_ = 0;
        return say("Camera access is off. Turn it on in Settings › What apps can use.");
    }
    const Rect bottom{area.x, area.bottom() - 96, area.w, 96}, view{area.x, area.y, area.w, area.h - 96};
    if (f.drawing()) {
        seeing_ = kUnseen;
        if (view_.width() != kWidth) view_.resize(kWidth, kHeight);
        viewfinder_->capture(view_, time_);
        draw_surface(f, view_, view);
        if (flash_ > 0) f.fill(view, kWhite.with_alpha(flash_ / 0.15f));
    }
    f.fill({view.x, view.y, view.w, 28}, kBlack.with_alpha(0.6f));
    f.paragraph(std::string(viewfinder_->name()), view.x + 12, view.y + 19, view.w - 24, 1, 20, {14, Weight::regular, kWhite});
    const Vec2 middle = bottom.centre();
    Path ring, disc;
    ring.circle(middle, 34);
    disc.circle(middle, 27);
    if (Canvas* c = f.canvas()) {
        c->fill(ring, kWhite);
        Path gap;
        gap.circle(middle, 31);
        c->fill(gap, kBlack);
        c->fill(disc, kWhite);
    }
    f.spot("Take a photo", {middle.x - 36, middle.y - 36, 72, 72}, [this] { shoot(); });
    const Rect album{area.x + 20, middle.y - 28, 56, 56};
    f.fill(album, kPanel);
    if (last_) draw_surface(f, *last_, album);
    else f.icon(Icon::photos, album.inset(14), kWhite);
    f.spot("Photos", album, [this] { if (open_photos) open_photos(); });
}
bool Camera::card(Frame& f, Rect area) {
    f.fill(area, kPanel);
    if (last_) draw_surface(f, *last_, area);
    else f.icon(Icon::camera, {area.centre().x - 28, area.centre().y - 28, 56, 56}, kWhite);
    return true;
}
} // namespace parama::apps
