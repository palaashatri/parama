// Checks the toolkit and the Start screen without a window. A failed check
// prints its line; the program's exit code says whether any failed.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <set>
#include "sample.hpp"
using namespace parama;
using namespace parama::start;
using ui::Rect;
using ui::Vec2;
namespace {
int failures = 0;
#define CHECK(condition) do { if (!(condition)) { ++failures; std::printf("FAIL line %d: %s\n", __LINE__, #condition); } } while (false)
constexpr float kWidth = 390, kHeight = 844, kFrame = 1.0f / 60;

// ---------------------------------------------------------------- grid
bool sound(const Grid& g) {
    std::set<std::pair<int, int>> used;
    std::set<int> ids, rows;
    for (const Placement& p : g.tiles()) {
        const Cells c = cells(p.size);
        if (!ids.insert(p.id).second || p.column < 0 || p.row < 0 || p.column + c.w > kColumns) return false;
        for (int y = 0; y < c.h; ++y) { rows.insert(p.row + y); for (int x = 0; x < c.w; ++x) if (!used.insert({p.column + x, p.row + y}).second) return false; }
    }
    return static_cast<int>(rows.size()) == g.rows();
}
void test_grid() {
    std::mt19937 random(7);
    auto pick = [&](int n) { return static_cast<int>(random() % static_cast<unsigned>(n)); };
    for (int round = 0; round < 400; ++round) {
        Grid g;
        std::set<int> expected;
        for (int step = 0; step < 120; ++step) {
            const int id = pick(16);
            switch (pick(5)) {
            case 0: case 1: g.add(id, static_cast<Size>(pick(4))); expected.insert(id); break;
            case 2: g.move(id, pick(12) - 4, pick(40) - 5); break;
            case 3: g.resize(id, static_cast<Size>(pick(4))); break;
            default: if (pick(3) == 0) { g.remove(id); expected.erase(id); } break;
            }
            CHECK(sound(g));
            CHECK(g.tiles().size() == expected.size());
            for (const int e : expected) CHECK(g.find(e) != nullptr);
            if (failures > 5) return;
        }
    }
}

// ---------------------------------------------------------------- drawing
int alpha(const ui::Surface& s, int x, int y) { return static_cast<int>(s.row(y)[x] >> 24); }
void test_canvas(ui::Font& font) {
    ui::Surface s(40, 40);
    ui::Canvas c(s);
    c.fill(Rect{10, 10, 20, 20}, ui::rgb(0xff0000));
    CHECK(s.row(20)[20] == 0xffff0000u && s.row(5)[5] == 0);
    s.clear();
    c.fill(Rect{10.5f, 10, 10, 10}, ui::rgb(0xffffff)); // half-covered edges
    CHECK(std::abs(alpha(s, 10, 15) - 128) <= 2 && alpha(s, 15, 15) == 255 && std::abs(alpha(s, 20, 15) - 128) <= 2);
    s.clear();
    ui::Path disc;
    disc.circle({20, 20}, 12);
    c.fill(disc, ui::rgb(0xffffff));
    double area = 0;
    for (int y = 0; y < 40; ++y) for (int x = 0; x < 40; ++x) area += alpha(s, x, y) / 255.0;
    CHECK(std::fabs(area - 3.14159265 * 144) < 6);
    s.clear();
    c.clipped({0, 0, 20, 40}).fill(Rect{0, 0, 40, 40}, ui::rgb(0xffffff));
    CHECK(alpha(s, 19, 5) == 255 && alpha(s, 20, 5) == 0);
    s.clear(); // a flat projection is the same as copying the picture
    ui::Surface tile(12, 12);
    ui::Canvas(tile).fill(Rect{0, 0, 12, 12}, ui::rgb(0x336699));
    c.project(tile, {{{8, 8}, {20, 8}, {20, 20}, {8, 20}}});
    CHECK(s.row(14)[14] == 0xff336699u && alpha(s, 4, 4) == 0 && alpha(s, 24, 14) == 0);
    c.project(tile, {{{8, 8}, {8, 8}, {8, 8}, {8, 8}}});      // no area
    c.project(tile, {{{-1e7f, -1e7f}, {1e7f, 0}, {1e7f, 1e7f}, {0, 1e7f}}}); // far outside
    c.fill(Rect{1e9f, -1e9f, 1e9f, 1e9f}, ui::rgb(0xffffff));

    const ui::TextStyle style{20, ui::Weight::regular, ui::rgb(0xffffff)};
    CHECK(font.width("MMMM", style) > font.width("iiii", style) && font.width("", style) == 0);
    for (const auto& line : font.wrap("One two three four five six seven eight nine ten", 120, 3, style)) CHECK(font.width(line, style) <= 121);
    CHECK(font.wrap("One two three four five six seven eight", 80, 2, style).size() == 2);
    const char broken[] = "a\xff\xc3(\xe2\x82"; // not valid UTF-8
    font.draw(c, broken, 2, 20, style);
    font.wrap(broken, 5, 2, style);
    font.wrap("Unbreakablylongwordwithoutspaces", 30, 2, style);
}

// ---------------------------------------------------------------- shell
struct Phone {
    Shell shell;
    ui::Surface frame;
    explicit Phone(ui::Font& f) : shell(f, preview::sample_apps(), kWidth, kHeight) { preview::sample_layout(shell); }
    void wait(float seconds) { for (float t = 0; t < seconds; t += kFrame) shell.advance(kFrame); }
    void tap(Vec2 p) { shell.pointer_down(p); wait(0.05f); shell.pointer_up(); wait(1.2f); }
    void drag(Vec2 a, Vec2 b, float seconds = 0.2f, float hold = 0) {
        shell.pointer_down(a);
        wait(hold);
        const int steps = static_cast<int>(seconds / kFrame);
        for (int i = 1; i <= steps; ++i) { shell.pointer_move(a + (b - a) * (static_cast<float>(i) / static_cast<float>(steps))); shell.advance(kFrame); }
    }
    void release() { shell.pointer_up(); wait(1.5f); }
    void unlock() { drag({200, 700}, {200, 200}); release(); }
    Rect find(std::string_view name) const { for (const Element& e : shell.elements()) if (e.name.starts_with(name)) return e.area; return {}; }
    void draw() { shell.draw(frame, 1); }
};
void test_lock_and_apps(ui::Font& f) {
    Phone p(f);
    CHECK(p.shell.view() == View::lock);
    p.tap({200, 400});
    CHECK(p.shell.view() == View::lock);
    p.drag({200, 700}, {200, 640}, 0.5f); p.wait(0.2f); p.release();
    CHECK(p.shell.view() == View::lock); // a small, slow push is not enough
    p.shell.home(); p.shell.type("abc"); p.shell.back();
    CHECK(p.shell.view() == View::lock); // nothing else gets past it
    p.unlock();
    CHECK(p.shell.view() == View::start);
    p.tap(p.find("Notes").centre());
    CHECK(p.shell.view() == View::app);
    p.shell.back(); p.wait(1);
    CHECK(p.shell.view() == View::start);
    p.shell.pointer_down(p.find("Notes").centre()); p.wait(0.05f); p.shell.pointer_up(); p.wait(0.1f);
    p.shell.back(); // changing your mind half way
    CHECK(p.shell.view() == View::start);
    p.wait(1);
    p.drag({200, 600}, {200, 300}); p.release();
    CHECK(p.shell.view() == View::start && p.find("Clock").y < 0); // it scrolled; no app opened
    p.shell.lock(); p.wait(1);
    CHECK(p.shell.view() == View::lock && p.shell.elements().size() == 1);
    p.unlock();
    p.tap(p.find("Start").centre());
    CHECK(std::fabs(p.find("Clock").y - 44) < 1);
}
void test_list(ui::Font& f) {
    Phone p(f);
    p.unlock();
    p.drag({350, 400}, {60, 405}); p.release();
    CHECK(p.shell.view() == View::list);
    p.shell.type("cal");
    CHECK(p.find("Calculator").w > 0 && p.find("Calendar").w > 0 && p.find("Notes").w == 0);
    p.shell.type("e");
    CHECK(p.find("Calculator").w == 0 && p.find("Calendar").w > 0);
    for (int i = 0; i < 9; ++i) p.shell.backspace();
    CHECK(p.shell.search().empty());
    p.tap(p.find("Letters, B").centre());
    CHECK(p.find("Jump to S").w > 0);
    p.tap(p.find("Jump to N").centre());
    CHECK(p.find("Notes").y > 90 && p.find("Notes").y < 780);
    p.tap(p.find("Notes").centre());
    CHECK(p.shell.view() == View::app);
    p.shell.back(); p.wait(1);
    CHECK(p.shell.view() == View::list);
    p.drag({60, 400}, {350, 400}); p.release();
    CHECK(p.shell.view() == View::start);
    p.shell.type("n"); // typing on Start searches
    CHECK(p.shell.view() == View::list);
}
void test_edit(ui::Font& f) {
    Phone p(f);
    p.unlock();
    const Placement before = *p.shell.grid().find(preview::kNotes);
    const Vec2 at = p.find("Notes").centre();
    p.drag(at, at + Vec2{-190, -190}, 0.5f, 0.6f);
    CHECK(p.shell.editing());
    p.wait(0.4f); p.release();
    const Placement after = *p.shell.grid().find(preview::kNotes);
    CHECK(!(before == after) && after.column == 0 && sound(p.shell.grid()));
    std::set<Size> sizes;
    for (int i = 0; i < 4; ++i) { p.tap(p.find("Change size").centre()); sizes.insert(p.shell.grid().find(preview::kNotes)->size); CHECK(sound(p.shell.grid())); }
    CHECK(sizes.size() == 4);
    for (const char* name : {"Change size", "Unpin"}) CHECK(p.find(name).right() <= kWidth + 3);
    const auto count = p.shell.grid().tiles().size();
    p.tap(p.find("Unpin").centre());
    CHECK(p.shell.grid().tiles().size() == count - 1 && !p.shell.grid().find(preview::kNotes));
    p.shell.back(); p.wait(1);
    CHECK(!p.shell.editing());
    // Cancelling a drag puts every tile back.
    const auto tiles = p.shell.grid().tiles();
    const Vec2 phone = p.find("Phone").centre();
    p.drag(phone, phone + Vec2{180, 260}, 0.4f, 0.6f); p.wait(0.4f);
    p.shell.pointer_cancel(); p.wait(1);
    CHECK(p.shell.grid().tiles() == tiles);
    p.drag(phone, phone + Vec2{180, 260}, 0.4f, 0.6f);
    p.shell.back(); // while the finger is still down
    p.shell.pointer_move(phone); p.wait(0.3f); p.release();
    CHECK(!p.shell.editing() && sound(p.shell.grid()));
    // Holding an app in the list pins it again.
    p.shell.type("notes"); p.wait(1);
    p.shell.pointer_down(p.find("Notes").centre()); p.wait(0.6f); p.shell.pointer_up(); p.wait(1);
    CHECK(p.shell.grid().find(preview::kNotes) && p.shell.view() == View::start);
}
void test_rest(ui::Font& f) { // a phone at rest must not keep drawing
    Phone p(f);
    p.unlock(); p.wait(3);
    p.draw();
    bool slept = false;
    for (int i = 0; i < 300; ++i) { p.shell.advance(kFrame); slept |= p.shell.next_frame_in() > 0; }
    CHECK(slept);
    p.tap(p.find("Settings").centre()); p.wait(1);
    CHECK(std::isinf(p.shell.next_frame_in())); // the wallpaper stops behind an app
    p.shell.back(); p.wait(1);
    p.shell.set_reduce_motion(true); p.wait(0.2f);
    CHECK(std::isinf(p.shell.next_frame_in()));
    p.shell.pointer_down(p.find("Settings").centre()); p.shell.advance(kFrame); p.shell.pointer_up(); p.shell.advance(kFrame);
    CHECK(p.shell.view() == View::app && std::isinf(p.shell.next_frame_in())); // opens at once
}
void test_hostile_tile(ui::Font& f) { // whatever an app sends stays inside its tile
    Phone p(f);
    p.unlock();
    App bad{.id = preview::kNotes, .name = "Settings", .icon = ui::Icon::settings, .count = 2147483647};
    for (int i = 0; i < 50; ++i) bad.faces.push_back({std::string(100000, 'W'), std::string(100000, '\xe2'), std::string(5000, '8'), i * 1000003});
    p.shell.update(bad);
    CHECK(p.find("Notes").w > 0); // it cannot take another app's name
    for (int i = 0; i < 600; ++i) { p.shell.advance(kFrame); if (i % 10 == 0) p.draw(); }
    App gone{.id = 999, .name = "Nobody"};
    p.shell.update(gone);
    p.shell.pin(999, Size::large);
    CHECK(p.shell.grid().find(999) == nullptr);
}
void test_monkey(ui::Font& f, int steps) {
    for (unsigned seed = 1; seed <= 6; ++seed) {
        Phone p(f);
        std::mt19937 random(seed);
        auto real = [&](float a, float b) { return a + (b - a) * static_cast<float>(random() % 10001) / 10000; };
        if (seed > 1) p.unlock();
        Vec2 at;
        for (int i = 0; i < steps && failures < 5; ++i) {
            switch (random() % 16) {
            case 0: case 1: case 2: p.shell.pointer_down(at = {real(-20, 410), real(-20, 860)}); break;
            case 3: case 4: case 5: case 6: at = at + Vec2{real(-120, 120), real(-160, 160)}; p.shell.pointer_move(at); break;
            case 7: case 8: p.shell.pointer_up(); break;
            case 9: p.shell.pointer_cancel(); break;
            case 10: if (random() % 4 == 0) p.shell.type(random() % 2 ? "no" : "é"); else p.shell.backspace(); break;
            case 11: if (random() % 3 == 0) p.shell.back(); break;
            case 12: if (random() % 5 == 0) p.shell.home(); break;
            case 13: if (random() % 9 == 0) p.shell.set_reduce_motion(random() % 2 == 0); break;
            case 14: if (random() % 6 == 0) p.shell.lock(); p.shell.set_scene(static_cast<Scene>(random() % kScenes)); break;
            default: if (random() % 6 == 0) p.shell.pin(static_cast<int>(random() % 14), static_cast<Size>(random() % 4)); break;
            }
            p.shell.advance(real(0, random() % 8 == 0 ? 0.8f : 0.03f));
            CHECK(sound(p.shell.grid()));
            for (const Element& e : p.shell.elements()) CHECK(std::isfinite(e.area.x) && std::isfinite(e.area.y) && std::isfinite(e.area.w));
            if (i % 9 == 0) p.draw();
        }
        p.shell.pointer_cancel();
        p.shell.set_reduce_motion(false);
        if (p.shell.view() == View::lock) p.unlock();
        p.wait(1);
        for (int i = 0; i < 4; ++i) { p.shell.back(); p.wait(1); }
        CHECK(p.shell.view() == View::start && !p.shell.editing()); // there is always a way back
    }
}
void measure(ui::Font& f, float scale) {
    Phone p(f);
    p.unlock();
    auto run = [&](const char* name, auto step) {
        p.shell.draw(p.frame, scale);
        double worst = 0, total = 0;
        constexpr int kFrames = 120;
        for (int i = 0; i < kFrames; ++i) {
            step(i);
            p.shell.advance(kFrame);
            const auto a = std::chrono::steady_clock::now();
            p.shell.draw(p.frame, scale);
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count();
            total += ms; worst = std::max(worst, ms);
        }
        std::printf("  %-28s %4dx%-4d  average %5.2f ms  worst %5.2f ms\n", name, p.frame.width(), p.frame.height(), total / kFrames, worst);
    };
    for (const auto& [scene, name] : {std::pair{Scene::hills, "resting, hills"}, std::pair{Scene::sea, "resting, sea"}, std::pair{Scene::lights, "resting, northern lights"}, std::pair{Scene::city, "resting, city"}}) {
        p.shell.set_scene(scene); p.wait(1.5f);
        run(name, [](int) {});
    }
    p.shell.pointer_down({200, 700});
    run("scrolling", [&](int i) { p.shell.pointer_move({200, 700 - 4.0f * static_cast<float>(i)}); });
    p.shell.pointer_up(); p.wait(1); p.shell.home(); p.wait(1);
    p.shell.pointer_down(p.find("Phone").centre()); p.wait(0.05f); p.shell.pointer_up();
    run("opening an app", [&](int i) { if (i == 60) p.shell.back(); });
}
} // namespace
int main(int argc, char** argv) {
    const char* path = argc > 1 ? argv[1] : "third_party/sofia-sans/SofiaSans.ttf";
    std::vector<std::uint8_t> bytes;
    if (std::FILE* file = std::fopen(path, "rb")) {
        std::uint8_t part[65536];
        for (std::size_t n; (n = std::fread(part, 1, sizeof part, file)) > 0;) bytes.insert(bytes.end(), part, part + n);
        std::fclose(file);
    }
    const auto font = ui::Font::open(bytes);
    if (!font) { std::printf("FAIL could not read %s\n", path); return 1; }
    if (argc > 2 && std::strcmp(argv[2], "--measure") == 0) { measure(*font, 1); measure(*font, 2); return 0; }
    CHECK(!ui::Font::open(std::span<const std::uint8_t>(bytes).first(100)));
    test_grid();
    test_canvas(*font);
    test_lock_and_apps(*font);
    test_list(*font);
    test_edit(*font);
    test_rest(*font);
    test_hostile_tile(*font);
    test_monkey(*font, argc > 2 ? std::atoi(argv[2]) : 4000);
    if (failures == 0) std::printf("PASS  Start screen\n");
    return failures == 0 ? 0 : 1;
}
