// Drives one app's page the way a finger does: by what is on the screen.
#pragma once
#include <random>
#include "check.hpp"
#include "parama/ui/page.hpp"
namespace {
using parama::ui::Element;
using parama::ui::Rect;
using parama::ui::Vec2;
namespace ui = parama::ui;
constexpr Rect kPhoneArea{0, 36, 390, 756}, kWindowArea{0, 0, 696, 426};
struct Screen {
    ui::Page& page;
    Rect area = kPhoneArea;
    ui::Surface surface{700, 844};
    void wait(float seconds = 0.6f) { for (float t = 0; t < seconds; t += kFrame) page.advance(kFrame); }
    void draw() { surface.resize(surface.width(), surface.height()); ui::Canvas c(surface); page.draw(c, area); } // onto a clean surface
    Rect find(std::string_view name) {
        for (const Element& e : page.elements(area)) if (e.name.starts_with(name)) return e.area;
        return {};
    }
    bool has(std::string_view name) { return find(name).w > 0; }
    bool tap(std::string_view name) {
        const Rect r = find(name);
        if (r.w <= 0) { std::printf("  nothing called %.*s\n", static_cast<int>(name.size()), name.data()); for (const Element& e : page.elements(area)) std::printf("    [%s]\n", e.name.c_str()); return false; }
        page.pointer_down(r.centre(), area);
        wait(0.05f);
        page.pointer_up();
        wait();
        return true;
    }
    void swipe(Vec2 from, Vec2 to) {
        page.pointer_down(from, area);
        for (int i = 1; i <= 10; ++i) { page.pointer_move(from + (to - from) * (static_cast<float>(i) / 10)); page.advance(kFrame); }
        page.pointer_up();
        wait(1);
    }
    // Every control has a name a screen reader can say, and stays on the screen.
    void named() {
        for (const Element& e : page.elements(area)) {
            CHECK(!e.name.empty());
            CHECK(e.area.x >= area.x - 1 && e.area.y >= area.y - 1 && e.area.right() <= area.right() + 1 && e.area.bottom() <= area.bottom() + 1);
        }
    }
};
// Random touches and keys on one page, in a phone's shape and a small window's.
[[maybe_unused]] void poke(ui::Font& font, parama::ui::Device& device, ui::Page& page, int touches) {
    std::mt19937 random(5);
    page.attach(font, device);
    Screen s{page};
    for (int i = 0; i < touches; ++i) {
        if (i % 300 == 0) { s.area = (i / 300) % 2 ? Rect{0, 0, 320, 316} : i % 900 == 0 ? kPhoneArea : kWindowArea; device.text_scale = i % 600 == 0 ? 1.3f : 1.0f; }
        const auto spots = page.elements(s.area);
        const Vec2 at = !spots.empty() && random() % 4 ? spots[random() % spots.size()].area.centre()
                                                      : Vec2{static_cast<float>(random() % 700), static_cast<float>(random() % 844)};
        switch (random() % 8) {
        case 0: page.back(); break;
        case 1: page.type(random() % 2 ? "a" : "7"); break;
        case 2: page.backspace(); break;
        case 3: s.swipe(at, at + Vec2{static_cast<float>(random() % 401) - 200, static_cast<float>(random() % 401) - 200}); break;
        default: page.pointer_down(at, s.area); page.advance(random() % 16 == 0 ? 0.7f : 0.02f); page.pointer_up(); break;
        }
        page.advance(0.1f);
        if (i % 25 == 0) s.draw();
    }
    page.pointer_cancel();
}
} // namespace
