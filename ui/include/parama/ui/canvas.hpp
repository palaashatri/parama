// Software drawing into memory. No operating system calls.
#pragma once
#include <array>
#include <span>
#include <vector>
#include "parama/ui/geometry.hpp"
namespace parama::ui {
// Pixels are premultiplied ARGB, one 32-bit word each.
class Surface {
public:
    Surface() = default;
    Surface(int width, int height) { resize(width, height); }
    void resize(int width, int height);
    void clear() { std::fill(pixels_.begin(), pixels_.end(), 0u); }
    int width() const { return width_; }
    int height() const { return height_; }
    std::uint32_t* row(int y) { return pixels_.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(width_); }
    const std::uint32_t* row(int y) const { return pixels_.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(width_); }
    std::span<const std::uint32_t> pixels() const { return pixels_; }
private:
    int width_ = 0, height_ = 0;
    std::vector<std::uint32_t> pixels_;
};
// Four corners: top left, top right, bottom right, bottom left.
using Quad = std::array<Vec2, 4>;
// Draws in layout units, scaled to pixels. Copies share the surface, so a
// clipped or moved canvas is made by value and simply dropped afterwards.
class Canvas {
public:
    explicit Canvas(Surface& target, float scale = 1);
    float scale() const { return scale_; }
    Canvas clipped(Rect area) const;
    Canvas moved(float dx, float dy) const;
    bool visible(Rect area) const;
    void fill(Rect area, Color color);
    void outline(Rect area, float thickness, Color color);
    void gradient(Rect area, Color top, Color bottom);
    void fill(const Path& path, Color color);
    // An alpha mask positioned in pixels, used for glyphs.
    void mask(int px, int py, int width, int height, const std::uint8_t* alpha, Color color);
    void image(const Surface& source, Vec2 at, float opacity = 1);
    // Scaled to fill an upright rectangle; far cheaper than project().
    void stretch(const Surface& source, Rect area);
    void project(const Surface& source, const Quad& corners, float opacity = 1, float brightness = 1);
    Vec2 to_pixels(Vec2 p) const { return {origin_.x + p.x * scale_, origin_.y + p.y * scale_}; }
private:
    void row_mask(int y, int x0, int count, const float* coverage, Color color);
    Surface* target_;
    float scale_;
    Vec2 origin_{};
    int left_, top_, right_, bottom_; // clip, in pixels
};
} // namespace parama::ui
