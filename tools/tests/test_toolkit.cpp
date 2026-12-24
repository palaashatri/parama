// The toolkit's shared pieces: outlines, pictures and touchable screens.
#include "check.hpp"
#include "parama/ui/keyboard.hpp"
#include "parama/ui/page.hpp"
#include "parama/ui/path.hpp"
#include "parama/ui/picture.hpp"
using namespace parama::ui;
namespace {
void test_outline() {
    const auto square = outline("M2 3h4v5H2z");
    CHECK(square.size() == 1 && square[0].closed && square[0].points.size() == 5);
    CHECK(square[0].points[2].x == 6 && square[0].points[2].y == 8);
    // "s" mirrors the previous curve's handle; both curves end where they say.
    const auto wave = outline("M0 0c10 0 10 10 20 10s10-10 20-10");
    CHECK(wave.size() == 1 && !wave[0].closed);
    const Vec2 end = wave[0].points.back();
    CHECK(std::fabs(end.x - 40) < 0.01f && std::fabs(end.y) < 0.01f);
    CHECK(wave[0].points.size() > 10);
    // Nonsense ends the outline instead of looping or reading past the end.
    for (const char* bad : {"", "M", "M1", "q 1 2 3 4", "M1 2 L", "M1 2 3", "zzzz", "M 1e40 1e40 h nan"}) (void)outline(bad);
}
void test_picture(Font&) {
    for (int variant = 0; variant < kPictures; ++variant) {
        Surface a(120, 90), b(120, 90);
        Canvas ca(a), cb(b);
        draw_picture(ca, {0, 0, 120, 90}, variant);
        draw_picture(cb, {0, 0, 120, 90}, variant);
        int holes = 0;
        for (const std::uint32_t p : a.pixels()) holes += (p >> 24) < 250; // blending may round one step down
        CHECK(holes == 0 && differences(a, b) == 0); // it covers its area, the same every time
        if (variant > 0) {
            Surface first(120, 90);
            Canvas cf(first);
            draw_picture(cf, {0, 0, 120, 90}, variant - 1);
            CHECK(differences(a, first) > 500);
        }
    }
    Surface s(40, 40);
    Canvas c(s);
    draw_picture(c, {10, 10, 20, 20}, -7); // any number names some picture
    CHECK(pixel(s, 5, 5) == 0 && (pixel(s, 20, 20) >> 24) >= 250);
}
struct Counter : Page {
    int taps = 0, holds = 0, under = 0;
    bool tall = false;
    void build(Frame& f, Rect area) override {
        header(f, area, "Test", {"First", "Second"});
        Frame body = scrolled(f, {area.x, area.y + 100, area.w, area.h - 100}, tall ? 2000.0f : 100.0f);
        body.spot("Under", {area.x, area.y + 100, 200, 60}, [this] { ++under; });
        body.spot("Over", {area.x, area.y + 100, 100, 60}, [this] { ++taps; }, [this] { ++holds; });
        body.fill({area.x, area.y + 100, 100, 60}, rgb(0xffffff));
    }
};
void test_page(Font& font) {
    Device device;
    Counter p;
    p.attach(font, device);
    const Rect area{0, 36, 390, 756};
    Surface s(390, 844);
    Canvas canvas(s);
    p.draw(canvas, area);
    CHECK(pixel(s, 10, 140) == 0xffffffffu);
    auto tap = [&](Vec2 at, float seconds = 0.05f) {
        p.pointer_down(at, area);
        for (float t = 0; t < seconds; t += kFrame) p.advance(kFrame);
        p.pointer_up();
        for (int i = 0; i < 60; ++i) p.advance(kFrame);
    };
    tap({10, 150});
    CHECK(p.taps == 1 && p.under == 0); // the topmost thing wins
    tap({150, 150});
    CHECK(p.under == 1);
    tap({10, 150}, 0.7f);
    CHECK(p.holds == 1 && p.taps == 1); // a hold is not also a tap
    CHECK(p.page() == 0);
    p.pointer_down({300, 400}, area); // a sideways swipe turns the pivot
    for (int i = 1; i <= 8; ++i) { p.pointer_move({300 - 30.0f * static_cast<float>(i), 402}); p.advance(kFrame); }
    p.pointer_up();
    for (int i = 0; i < 90; ++i) p.advance(kFrame);
    CHECK(p.page() == 1 && !p.moving());
    bool first = false;
    for (const Element& e : p.elements(area)) first |= e.name == "First";
    CHECK(first); // the other heading can still be tapped
    p.tall = true;
    p.draw(canvas, area);
    p.pointer_down({200, 600}, area);
    for (int i = 1; i <= 8; ++i) { p.pointer_move({200, 600 - 25.0f * static_cast<float>(i)}); p.advance(kFrame); }
    p.pointer_up();
    for (int i = 0; i < 200; ++i) p.advance(kFrame);
    const int before = p.taps;
    tap({10, 150});
    CHECK(p.taps == before); // it scrolled away
    p.pointer_down({10, 150}, area);
    p.pointer_cancel();
    CHECK(!p.moving() || p.page() == 1);
}
struct Typing : Page {
    std::string text;
    Keyboard keyboard;
    void build(Frame& f, Rect area) override {
        keyboard.build(f, {area.x, area.bottom() - Keyboard::kHeight, area.w, Keyboard::kHeight},
                       [this](std::string_view t) { text += t; }, [this] { if (!text.empty()) text.pop_back(); });
    }
};
void test_keyboard(Font& font) {
    Device device;
    Typing p;
    p.attach(font, device);
    const Rect area{0, 36, 390, 756};
    auto press = [&](const char* name) {
        for (const Element& e : p.elements(area))
            if (e.name == name) { p.pointer_down(e.area.centre(), area); p.pointer_up(); return true; }
        return false;
    };
    CHECK(press("h") && press("i") && press("Space") && press("Shift") && press("A") && press("a"));
    CHECK(p.text == "hi Aa"); // shift lasts for one letter
    CHECK(press("Numbers and symbols") && press("4") && press("Letters") && press("Delete") && press("Enter"));
    CHECK(p.text == "hi Aa\n");
}
} // namespace
int main(int argc, char** argv) {
    const auto bytes = read_bytes(argc > 1 ? argv[1] : "third_party/sofia-sans/SofiaSans.ttf");
    const auto font = Font::open(bytes);
    if (!font) { std::printf("FAIL no font\n"); return 1; }
    test_outline();
    test_picture(*font);
    test_page(*font);
    test_keyboard(*font);
    if (failures == 0) std::printf("PASS  toolkit\n");
    return failures == 0 ? 0 : 1;
}
