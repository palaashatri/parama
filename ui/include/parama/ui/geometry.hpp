// Shapes, colours and small maths shared by the toolkit.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
namespace parama::ui {
struct Vec2 { float x = 0, y = 0; };
constexpr Vec2 operator+(Vec2 a, Vec2 b) { return {a.x + b.x, a.y + b.y}; }
constexpr Vec2 operator-(Vec2 a, Vec2 b) { return {a.x - b.x, a.y - b.y}; }
constexpr Vec2 operator*(Vec2 a, float k) { return {a.x * k, a.y * k}; }
struct Rect {
    float x = 0, y = 0, w = 0, h = 0;
    constexpr float right() const { return x + w; }
    constexpr float bottom() const { return y + h; }
    constexpr Vec2 centre() const { return {x + w / 2, y + h / 2}; }
    constexpr bool contains(Vec2 p) const { return p.x >= x && p.y >= y && p.x < x + w && p.y < y + h; }
    constexpr Rect inset(float d) const { return {x + d, y + d, w - 2 * d, h - 2 * d}; }
    constexpr Rect moved(float dx, float dy) const { return {x + dx, y + dy, w, h}; }
};
constexpr float mix(float a, float b, float t) { return a + (b - a) * t; }
constexpr float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
constexpr Rect mix(Rect a, Rect b, float t) {
    return {mix(a.x, b.x, t), mix(a.y, b.y, t), mix(a.w, b.w, t), mix(a.h, b.h, t)};
}
// Straight (not premultiplied) colour, 0..255 per channel.
struct Color {
    std::uint8_t r = 0, g = 0, b = 0, a = 255;
    constexpr Color with_alpha(float alpha) const {
        return {r, g, b, static_cast<std::uint8_t>(clamp01(alpha) * static_cast<float>(a) + 0.5f)};
    }
};
constexpr Color rgb(std::uint32_t hex) {
    return {static_cast<std::uint8_t>(hex >> 16), static_cast<std::uint8_t>(hex >> 8), static_cast<std::uint8_t>(hex), 255};
}
constexpr Color mix(Color a, Color b, float t) {
    auto channel = [t](std::uint8_t p, std::uint8_t q) {
        return static_cast<std::uint8_t>(mix(static_cast<float>(p), static_cast<float>(q), clamp01(t)) + 0.5f);
    };
    return {channel(a.r, b.r), channel(a.g, b.g), channel(a.b, b.b), channel(a.a, b.a)};
}
// Closed outlines, already flattened to straight lines.
struct Path {
    std::vector<std::vector<Vec2>> loops;
    void add(std::vector<Vec2> loop) { if (loop.size() > 2) loops.push_back(std::move(loop)); }
    void circle(Vec2 centre, float radius);
    // A line of the given width with round ends, as one filled shape.
    void stroke(const std::vector<Vec2>& points, float width);
};
} // namespace parama::ui
