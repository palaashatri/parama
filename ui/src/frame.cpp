#include "parama/ui/frame.hpp"
#include "parama/ui/picture.hpp"
namespace parama::ui {
const Spot* spot_at(const std::vector<Spot>& spots, Vec2 at) {
    for (std::size_t i = spots.size(); i > 0; --i) if (spots[i - 1].area.contains(at)) return &spots[i - 1];
    return nullptr;
}
Frame::Frame(Canvas* canvas, Font& font, const Device& device, std::vector<Spot>& spots) : font_(&font), device_(&device), spots_(&spots) {
    if (canvas) canvas_ = *canvas;
}
void Frame::picture(Rect area, int variant) { if (canvas_) draw_picture(*canvas_, area, variant); }
void Frame::landscape(Rect area) { if (canvas_) draw_landscape(*canvas_, area); }
float Frame::text(std::string_view text, float x, float y, const TextStyle& style) {
    return canvas_ ? font_->draw(*canvas_, text, x, y, sized(style)) : x + width(text, style);
}
float Frame::paragraph(std::string_view text, float x, float y, float max_width, int lines, float leading, const TextStyle& style) {
    for (const std::string& line : wrap(text, max_width, lines, style)) {
        this->text(line, x, y, style);
        y += leading * device_->text_scale;
    }
    return y;
}
void Frame::spot(std::string name, Rect area, std::function<void()> tap, std::function<void()> hold) {
    area = area.moved(offset_.x, offset_.y);
    const float x = std::max(area.x, clip_.x), y = std::max(area.y, clip_.y);
    const float w = std::min(area.right(), clip_.right()) - x, h = std::min(area.bottom(), clip_.bottom()) - y;
    if (w <= 0 || h <= 0) return;
    spots_->push_back({std::move(name), {x, y, w, h}, std::move(tap), std::move(hold)});
}
Frame Frame::clipped(Rect area) const {
    Frame f = *this;
    if (f.canvas_) f.canvas_ = f.canvas_->clipped(area);
    const Rect outer = area.moved(offset_.x, offset_.y);
    const float x = std::max(outer.x, clip_.x), y = std::max(outer.y, clip_.y);
    f.clip_ = {x, y, std::max(0.0f, std::min(outer.right(), clip_.right()) - x), std::max(0.0f, std::min(outer.bottom(), clip_.bottom()) - y)};
    return f;
}
Frame Frame::moved(float dx, float dy) const {
    Frame f = *this;
    if (f.canvas_) f.canvas_ = f.canvas_->moved(dx, dy);
    f.offset_ = offset_ + Vec2{dx, dy};
    return f;
}
void draw_switch(Frame& f, Rect r, bool on) {
    const Color edge = on ? f.device().accent : rgb(0xA9A9B2);
    if (on) f.fill(r, f.device().accent);
    f.outline(r, 2, edge);
    // The knob's side says on or off, not only the colour.
    f.fill({on ? r.right() - 23 : r.x + 5, r.y + 5, 18, 18}, rgb(0xffffff));
}
void draw_button(Frame& f, Rect r, std::string_view label) {
    f.outline(r, 2, rgb(0xffffff));
    f.text_centre(label, r.centre().x, r.centre().y + 6, {19, Weight::regular, rgb(0xffffff)});
}
} // namespace parama::ui
