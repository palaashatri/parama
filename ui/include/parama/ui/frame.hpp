// One pass over a screen. It draws when there is a canvas, and always records
// what can be touched, so what is seen and what reacts cannot drift apart.
#pragma once
#include <functional>
#include <optional>
#include <string>
#include <vector>
#include "parama/ui/device.hpp"
#include "parama/ui/icon.hpp"
#include "parama/ui/text.hpp"
namespace parama::ui {
struct Element { std::string name; Rect area; }; // for tests and screen readers
struct Spot { std::string name; Rect area; std::function<void()> tap, hold; };
// The last thing drawn lies on top.
const Spot* spot_at(const std::vector<Spot>& spots, Vec2 at);
class Frame {
public:
    Frame(Canvas* canvas, Font& font, const Device& device, std::vector<Spot>& spots);
    const Device& device() const { return *device_; }
    bool drawing() const { return canvas_.has_value(); }
    void fill(Rect area, Color color) { if (canvas_) canvas_->fill(area, color); }
    void outline(Rect area, float thickness, Color color) { if (canvas_) canvas_->outline(area, thickness, color); }
    void gradient(Rect area, Color top, Color bottom) { if (canvas_) canvas_->gradient(area, top, bottom); }
    void icon(Icon which, Rect area, Color color, float line = 3) { if (canvas_) draw_icon(*canvas_, which, area, color, line); }
    void picture(Rect area, int variant);
    void landscape(Rect area);
    Canvas* canvas() { return canvas_ ? &*canvas_ : nullptr; }
    // Text is drawn and measured at the user's text size. y is the baseline.
    TextStyle sized(TextStyle style) const { style.size *= device_->text_scale; return style; }
    float width(std::string_view text, const TextStyle& style) const { return font_->width(text, sized(style)); }
    float text(std::string_view text, float x, float y, const TextStyle& style);
    void text_right(std::string_view text, float right, float y, const TextStyle& style) { this->text(text, right - width(text, style), y, style); }
    void text_centre(std::string_view text, float centre, float y, const TextStyle& style) { this->text(text, centre - width(text, style) / 2, y, style); }
    std::vector<std::string> wrap(std::string_view text, float max_width, int lines, const TextStyle& style) const { return font_->wrap(text, max_width, lines, sized(style)); }
    // Draws wrapped lines and returns the baseline below the last one.
    float paragraph(std::string_view text, float x, float y, float max_width, int lines, float leading, const TextStyle& style);
    void spot(std::string name, Rect area, std::function<void()> tap = {}, std::function<void()> hold = {});
    Frame clipped(Rect area) const;
    Frame moved(float dx, float dy) const;
    Font& font() { return *font_; }
private:
    std::optional<Canvas> canvas_;
    Font* font_;
    const Device* device_;
    std::vector<Spot>* spots_;
    Rect clip_{-1e6f, -1e6f, 2e6f, 2e6f}; // in the parent's units, after moving
    Vec2 offset_{};
};
// Shared controls, so they look and behave the same everywhere.
void draw_switch(Frame& f, Rect area, bool on);            // 58 by 28
void draw_button(Frame& f, Rect area, std::string_view label); // outlined
} // namespace parama::ui
