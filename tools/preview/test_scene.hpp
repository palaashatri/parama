// What the camera sees on a PC, which has none wired up: a drawn scene that
// moves, labelled as a test picture.
#pragma once
#include <cmath>
#include "parama/apps/services.hpp"
#include "parama/ui/picture.hpp"
namespace preview {
class TestScene final : public parama::apps::Viewfinder {
public:
    void capture(parama::ui::Surface& into, float seconds) override {
        using namespace parama::ui;
        Canvas c(into);
        const float w = static_cast<float>(into.width()), h = static_cast<float>(into.height());
        draw_picture(c, {0, 0, w, h}, 2);
        Path ball;
        ball.circle({w * (0.5f + 0.3f * std::sin(seconds)), h * (0.4f + 0.05f * std::cos(2 * seconds))}, w * 0.08f);
        c.fill(ball, rgb(0xffd36b));
    }
    std::string_view name() const override { return "Test picture: no camera is connected"; }
};
} // namespace preview
