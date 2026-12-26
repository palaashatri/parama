// Movement over time. Everything is a function of seconds, never of frames.
#pragma once
#include "parama/ui/geometry.hpp"
namespace parama::ui {
constexpr float ease_out(float t) { const float u = 1 - clamp01(t); return 1 - u * u * u; }
constexpr float ease_in(float t) { const float u = clamp01(t); return u * u * u; }
constexpr float ease_in_out(float t) {
    const float u = clamp01(t);
    return u < 0.5f ? 4 * u * u * u : 1 - (2 - 2 * u) * (2 - 2 * u) * (2 - 2 * u) / 2;
}
// The part of a shared 0..1 progress that belongs to one item in a sequence.
constexpr float staggered(float progress, float start, float length) { return clamp01((progress - start) / length); }
// A value that is pulled towards its target. It can be redirected at any
// moment and keeps its speed, which is what makes motion feel continuous.
struct Spring {
    float value = 0, target = 0, velocity = 0;
    float stiffness = 320, damping = 32;
    void jump(float to) { value = target = to; velocity = 0; }
    bool resting() const { return value == target && velocity == 0; }
    void step(float seconds);
};
// Free movement after a flick, with a springy stop at both ends.
struct Scroller {
    float offset = 0, velocity = 0, limit = 0; // offset runs from 0 to limit
    bool held = false;
    bool resting() const { return !held && velocity == 0 && offset >= 0 && offset <= limit; }
    void drag(float delta); // resists past the ends
    void step(float seconds);
};
} // namespace parama::ui
