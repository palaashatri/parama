#include "parama/ui/motion.hpp"
namespace parama::ui {
namespace {
constexpr float kStep = 1.0f / 480; // small enough for the stiffest spring used
template <typename Tick> void in_small_steps(float seconds, Tick tick) {
    for (float left = std::min(seconds, 0.25f); left > 0; left -= kStep) tick(std::min(left, kStep));
}
} // namespace
void Spring::step(float seconds) {
    if (resting()) return;
    in_small_steps(seconds, [this](float dt) {
        velocity += (stiffness * (target - value) - damping * velocity) * dt;
        value += velocity * dt;
    });
    // "Close enough" scales with the size of what is moving.
    const float near = 0.0005f * std::max(1.0f, std::fabs(target));
    if (std::fabs(target - value) < near && std::fabs(velocity) < near * 20) jump(target);
}
void Scroller::drag(float delta) {
    const float past = offset < 0 ? -offset : offset > limit ? offset - limit : 0;
    const bool outward = (offset < 0 && delta < 0) || (offset > limit && delta > 0);
    offset += outward ? delta / (1 + past / 40) : delta;
}
void Scroller::step(float seconds) {
    if (held || resting()) return;
    in_small_steps(seconds, [this](float dt) {
        const float past = offset < 0 ? offset : offset > limit ? offset - limit : 0;
        if (past != 0) velocity += (-260 * past - 32 * velocity) * dt;
        else velocity *= std::exp(-2.6f * dt);
        offset += velocity * dt;
    });
    if (std::fabs(velocity) < 6) {
        if (offset < 0 && offset > -0.4f) offset = 0;
        if (offset > limit && offset < limit + 0.4f) offset = limit;
        if (offset >= 0 && offset <= limit) velocity = 0;
    }
}
} // namespace parama::ui
