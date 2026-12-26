// The toolkit's shared pieces: outlines, pictures and touchable screens.
#include <cstdlib>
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
    // An arc ends where it says and stays on its circle, the long way round
    // when asked to; flags may be run together.
    for (const char* text : {"M40 24a16 16 0 1 1-5-12", "M40 24A16 16 0 11 35 12"}) {
        const auto arc = outline(text);
        CHECK(arc.size() == 1 && arc[0].points.size() > 20);
        if (arc.empty()) continue;
        float off = 0, low = 0;
        for (const Vec2 p : arc[0].points) {
            off = std::max(off, std::fabs(std::hypot(p.x - 24, p.y - 24) - 16));
            low = std::max(low, p.y);
        }
        const Vec2 last = arc[0].points.back();
        CHECK(off < 0.7f && low > 39 && std::fabs(last.x - 35) < 0.01f && std::fabs(last.y - 12) < 0.01f);
    }
    // Too small to reach: the radius grows. No radius: a straight line.
    const auto grown = outline("M0 0a1 1 0 0 1 10 0"), flat = outline("M0 0a0 5 0 0 1 10 0");
    CHECK(grown.size() == 1 && std::fabs(grown[0].points.back().x - 10) < 0.01f);
    CHECK(flat.size() == 1 && flat[0].points.size() == 2);
    // Nonsense ends the outline instead of looping or reading past the end.
    for (const char* bad : {"", "M", "M1", "q 1 2 3 4", "M1 2 L", "M1 2 3", "zzzz", "M 1e40 1e40 h nan", "M0 0a", "M0 0a5 5 0 2 1 3 3", "M0 0a5 5 0 1", "M0 0a1e38 1e38 0 0 1 1 1"}) (void)outline(bad);
}
// A line made of many short pieces looks the same as one long piece: joints do
// not make it heavier. Ends are cut square and corners come to a point.
void test_stroke() {
    auto draw = [](const std::vector<Vec2>& points, float width = 3) {
        Surface s(60, 40);
        Canvas c(s);
        Path path;
        path.stroke(points, width);
        c.fill(path, rgb(0xffffff));
        return s;
    };
    std::vector<Vec2> many;
    for (int i = 0; i <= 80; ++i) many.push_back({5 + static_cast<float>(i) * 0.5f, 10 + static_cast<float>(i) * 0.2f});
    const Surface one = draw({{5, 10}, {45, 26}}), pieces = draw(many);
    int heavier = 0;
    for (int y = 0; y < 40; ++y)
        for (int x = 0; x < 60; ++x) heavier += std::abs(static_cast<int>(one.row(y)[x] >> 24) - static_cast<int>(pieces.row(y)[x] >> 24)) > 12;
    CHECK(heavier == 0);
    const Surface flat = draw({{10, 20}, {30, 20}});
    CHECK((pixel(flat, 10, 20) >> 24) == 255 && pixel(flat, 8, 20) == 0 && pixel(flat, 31, 20) == 0); // butt ends
    const Surface corner = draw({{10, 30}, {30, 30}, {30, 10}}, 6);
    CHECK((pixel(corner, 32, 32) >> 24) > 200); // the outer corner comes to a point
    // A closed shape joins its two ends the same way.
    const Surface square = draw({{10, 10}, {30, 10}, {30, 30}, {10, 30}, {10, 10}}, 6);
    CHECK((pixel(square, 7, 7) >> 24) > 200);
    // Doubling back and repeated points stay solid.
    const Surface back = draw({{10, 20}, {40, 20}, {40, 20}, {12, 20}});
    CHECK((pixel(back, 25, 20) >> 24) == 255 && (pixel(back, 39, 20) >> 24) == 255);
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
// Scaling a picture to a rectangle: the quick way draws what the general way does.
void test_stretch() {
    Surface source(13, 9);
    for (int y = 0; y < 9; ++y)
        for (int x = 0; x < 13; ++x) source.row(y)[x] = 0xff000000u | static_cast<std::uint32_t>(x * 19) << 16 | static_cast<std::uint32_t>(y * 27) << 8 | static_cast<std::uint32_t>((x + y) % 2 * 200);
    const auto apart = [](const Surface& a, const Surface& b) {
        int most = 0;
        for (std::size_t i = 0; i < a.pixels().size(); ++i)
            for (const int shift : {0, 8, 16, 24})
                most = std::max(most, std::abs(static_cast<int>(a.pixels()[i] >> shift & 255) - static_cast<int>(b.pixels()[i] >> shift & 255)));
        return most;
    };
    for (const float scale : {1.0f, 2.0f}) {
        for (const Rect r : {Rect{4, 6, 40, 30}, Rect{0, 0, 13, 9}, Rect{2, 2, 7, 5}, Rect{-10, -8, 90, 70}}) {
            Surface one(64, 48), other(64, 48);
            Canvas a(one, scale), b(other, scale);
            a.stretch(source, r);
            b.project(source, {{{r.x, r.y}, {r.right(), r.y}, {r.right(), r.bottom()}, {r.x, r.bottom()}}});
            CHECK(apart(one, other) <= 3);
            Canvas clip = Canvas(one, scale).clipped({1, 1, 6, 5});
            Surface before = one;
            clip.stretch(source, {0, 0, 50, 40});
            for (int y = 0; y < 48; ++y)
                for (int x = 0; x < 64; ++x)
                    if (x >= static_cast<int>(7 * scale) + 1 || y >= static_cast<int>(6 * scale) + 1) CHECK(one.row(y)[x] == before.row(y)[x]);
        }
    }
    // Nothing to draw, or nonsense: the target is left alone.
    Surface target(16, 16), blank(16, 16);
    Canvas c(target);
    c.stretch(Surface(), {0, 0, 16, 16});
    for (const Rect r : {Rect{0, 0, 0, 5}, Rect{0, 0, -4, -4}, Rect{100, 100, 5, 5}, Rect{-1e9f, 0, 5, 5}, Rect{0, 0, std::nanf(""), 4}}) c.stretch(source, r);
    CHECK(apart(target, blank) == 0);
    c.stretch(source, {-1e7f, -1e7f, 2e7f, 2e7f}); // far larger than the target
    CHECK(target.row(8)[8] >> 24 == 255);
}
int main(int argc, char** argv) {
    const auto bytes = read_bytes(argc > 1 ? argv[1] : "third_party/sofia-sans/SofiaSans.ttf");
    const auto font = Font::open(bytes);
    if (!font) { std::printf("FAIL no font\n"); return 1; }
    test_outline();
    test_stretch();
    test_stroke();
    test_picture(*font);
    test_page(*font);
    test_keyboard(*font);
    if (failures == 0) std::printf("PASS  toolkit\n");
    return failures == 0 ? 0 : 1;
}
