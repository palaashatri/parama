// Checks the toolkit and the Start screen without a window. A failed check
// prints its line; the program's exit code says whether any failed.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <set>
#include "sample.hpp"
#include "tape_speaker.hpp"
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
    preview::TapeSpeaker speaker;
    preview::Sample sample; // the programs outlive the shell's session
    Shell shell;
    ui::Surface frame;
    explicit Phone(ui::Font& f) : shell(f, preview::sample_apps(), kWidth, kHeight) {
        preview::sample_layout(shell);
        // More than a screenful, so that Start scrolls.
        shell.pin(preview::kClock, Size::wide);
        shell.pin(preview::kHabits, Size::medium);
        shell.pin(preview::kCamera, Size::medium);
        sample.install(shell.session(), &speaker);
    }
    void wait(float seconds) {
        for (float t = 0; t < seconds; t += kFrame) { sample.advance(kFrame); speaker.play(kFrame); shell.advance(kFrame); }
    }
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
    ui::Surface shot() { draw(); return frame; }
    void press(Vec2 p) { shell.pointer_down(p); shell.advance(kFrame); shell.pointer_up(); }
};
std::uint32_t pixel(const ui::Surface& s, float x, float y) { return s.row(static_cast<int>(y))[static_cast<int>(x)]; }
// How many pixels of an area differ between two frames.
int differences(const ui::Surface& a, const ui::Surface& b, Rect area = {0, 0, kWidth, kHeight}) {
    int count = 0;
    for (int y = std::max(0, static_cast<int>(area.y)); y < std::min(a.height(), static_cast<int>(area.bottom())); ++y)
        for (int x = std::max(0, static_cast<int>(area.x)); x < std::min(a.width(), static_cast<int>(area.right())); ++x)
            count += a.row(y)[x] != b.row(y)[x];
    return count;
}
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
    CHECK(p.shell.view() == View::start && p.find("Phone").y < 0); // it scrolled; no app opened
    p.shell.lock(); p.wait(1);
    CHECK(p.shell.view() == View::lock && p.shell.elements().size() == 1);
    p.unlock();
    p.tap(p.find("Start").centre());
    CHECK(std::fabs(p.find("Phone").y - 42) < 1);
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
    for (int i = 0; i < 50; ++i) bad.faces.push_back({std::string(100000, 'W'), std::string(100000, '\xe2'), std::string(5000, '8'), std::string(5000, '7'), i * 1000003});
    p.shell.update(bad);
    CHECK(p.find("Notes").w > 0); // it cannot take another app's name
    for (int i = 0; i < 600; ++i) { p.shell.advance(kFrame); if (i % 10 == 0) p.draw(); }
    App gone{.id = 999, .name = "Nobody"};
    p.shell.update(gone);
    p.shell.pin(999, Size::large);
    CHECK(p.shell.grid().find(999) == nullptr);
}
// Every way around works by touch alone, and the buttons can be put away.
void test_gestures(ui::Font& f) {
    Phone p(f);
    p.unlock();
    p.tap(p.find("Settings").centre());
    p.tap(p.find("Sound").centre());
    p.drag({4, 400}, {140, 405}); p.release(); // in from the left edge: back one screen
    CHECK(p.shell.view() == View::app && p.find("Sound").w > 0);
    p.drag({386, 400}, {250, 405}); p.release(); // from the right edge: out of the app
    CHECK(p.shell.view() == View::start);
    p.tap(p.find("Files").centre());
    p.drag({4, 400}, {24, 400}); p.release(); // too short to mean anything
    CHECK(p.shell.view() == View::app);
    p.drag({200, 830}, {200, 600}); p.release(); // up from the bottom: Start
    CHECK(p.shell.view() == View::start);
    p.tap(p.find("Files").centre());
    p.drag({200, 830}, {200, 600}); p.wait(0.6f); // ... and resting there: the open apps
    CHECK(p.shell.view() == View::switcher);
    p.release();
    CHECK(p.shell.view() == View::switcher);
    p.shell.home(); p.wait(1);
    p.drag({200, 830}, {200, 815}); p.release(); // a slip
    CHECK(p.shell.view() == View::start);

    p.shell.device().nav_buttons = false;
    p.wait(0.5f);
    CHECK(p.find("Back").w == 0 && p.find("All apps").w == 0);
    p.drag({300, 400}, {20, 400}); p.release(); // the app list is a drag away
    CHECK(p.shell.view() == View::list);
    p.drag({200, 838}, {200, 600}); p.release();
    CHECK(p.shell.view() == View::start);
    p.tap({60, 830}); // where Back was
    CHECK(p.shell.view() == View::start);
    p.tap(p.find("Files").centre());
    CHECK(p.shell.view() == View::app);
    p.drag({4, 400}, {140, 400}); p.release();
    CHECK(p.shell.view() == View::start);

    p.shell.lock(); p.wait(1);
    p.drag({4, 400}, {140, 400}); p.release(); // no gesture gets past the lock
    CHECK(p.shell.view() == View::lock);
}
// The side buttons of a phone.
void test_side_buttons(ui::Font& f) {
    Phone p(f);
    p.shell.set_reduce_motion(true); // so that only the volume changes the picture
    p.unlock();
    const int ringer = p.shell.device().ringer, media = p.shell.device().media_volume;
    const ui::Surface before = p.shot();
    p.shell.volume(1); p.wait(0.3f);
    CHECK(p.shell.device().ringer == ringer + 1 && p.shell.device().media_volume == media);
    CHECK(differences(before, p.shot(), {0, 36, kWidth, 80}) > 500); // it says how loud
    p.wait(3);
    CHECK(differences(before, p.shot(), {0, 36, kWidth, 80}) == 0);
    p.shell.device().sounding = true; // something is playing
    p.shell.volume(-1);
    CHECK(p.shell.device().media_volume == media - 1 && p.shell.device().ringer == ringer + 1);
    for (int i = 0; i < 40; ++i) p.shell.volume(1);
    CHECK(p.shell.device().media_volume == 15);
    for (int i = 0; i < 40; ++i) p.shell.volume(-1);
    CHECK(p.shell.device().media_volume == 0);
    CHECK(p.shell.next_frame_in() <= 0.1f); // sound has to be kept fed

    p.shell.device().sounding = false;
    p.shell.power(); p.wait(0.5f);
    const ui::Surface off = p.shot();
    CHECK(pixel(off, 200, 400) == 0xff000000u && std::isinf(p.shell.next_frame_in()));
    p.drag({200, 700}, {200, 200}); p.release();
    CHECK(p.shell.view() == View::lock);
    CHECK(pixel(p.shot(), 200, 400) == 0xff000000u); // touches do not wake it
    p.shell.power(); p.wait(0.5f);
    CHECK(p.shell.view() == View::lock && pixel(p.shot(), 200, 400) != 0xff000000u);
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
            case 14: if (random() % 6 == 0) p.shell.lock(); if (random() % 9 == 0) p.shell.power(); if (random() % 5 == 0) p.shell.volume(random() % 2 ? 1 : -1); if (random() % 9 == 0) p.shell.device().nav_buttons = random() % 2 == 0; p.shell.set_scene(static_cast<Scene>(random() % kScenes)); break;
            default:
                switch (random() % 24) {
                case 0: case 1: case 2: case 3: p.shell.pin(static_cast<int>(random() % 16), static_cast<Size>(random() % 4)); break;
                case 4: p.shell.open_panel(); break;
                case 5: p.shell.open_switcher(); break;
                case 6: p.shell.session().crash(static_cast<int>(random() % 16)); break;
                case 7: if (random() % 8 == 0) p.shell.session().uninstall(static_cast<int>(random() % 16)); break;
                case 8: p.shell.device().text_scale = random() % 2 ? 1.3f : 1.0f; break;
                case 9: case 10: case 11: case 12: p.shell.key(static_cast<Key>(random() % 5)); break;
                default: { // a tap on something that is there
                    const auto all = p.shell.elements();
                    if (!all.empty()) { const auto& e = all[random() % all.size()]; p.shell.pointer_down(e.area.centre()); p.shell.advance(kFrame); p.shell.pointer_up(); }
                }
                }
                break;
            }
            p.shell.advance(real(0, random() % 8 == 0 ? 0.8f : 0.03f));
            CHECK(sound(p.shell.grid()));
            for (const Element& e : p.shell.elements()) CHECK(std::isfinite(e.area.x) && std::isfinite(e.area.y) && std::isfinite(e.area.w));
            if (i % 9 == 0) p.draw();
        }
        p.shell.pointer_cancel();
        p.shell.set_reduce_motion(false);
        if (!p.shell.screen_on()) p.shell.power();
        if (p.shell.view() == View::lock) p.unlock();
        p.wait(1);
        for (int i = 0; i < 8 && (p.shell.view() != View::start || p.shell.editing()); ++i) { p.shell.back(); p.wait(1); }
        CHECK(p.shell.view() == View::start && !p.shell.editing()); // there is always a way back
    }
}
// ---------------------------------------------------------------- motion
// Under reduce motion every change still happens, just without travel: the frame
// right after it is already the final one.
void test_reduce_motion(ui::Font& f) {
    Phone p(f);
    p.shell.set_reduce_motion(true);
    auto still = [&](const char* what) {
        p.shell.advance(kFrame);
        const ui::Surface now = p.shot();
        p.wait(2);
        const int moved = differences(now, p.shot());
        if (moved != 0) { ++failures; std::printf("FAIL reduce motion: %s still travels (%d pixels)\n", what, moved); }
    };
    p.drag({200, 700}, {200, 200}); p.shell.pointer_up(); still("unlocking");
    p.press(p.find("Notes").centre()); still("opening an app");
    p.shell.back(); still("closing an app");
    p.press(p.find("All apps").centre()); still("all apps");
    p.press(p.find("Letters, B").centre()); still("the letter grid");
    p.press(p.find("Jump to N").centre()); still("jumping to a letter");
    p.shell.back(); still("leaving all apps");
    p.wait(1);
    p.shell.pointer_down(p.find("Phone").centre());
    for (int i = 0; i < 90 && !p.shell.editing(); ++i) p.shell.advance(kFrame);
    CHECK(p.shell.editing());
    still("starting to edit");
    p.shell.pointer_up(); still("letting go");
    p.press(p.find("Change size").centre()); still("resizing");
    p.press(p.find("Unpin").centre()); still("unpinning");
    p.shell.back(); still("leaving edit mode");
    p.shell.set_scene(Scene::sea); still("changing the wallpaper");
    p.shell.lock(); still("locking");
}
// Timed by the clock: one slow frame ends where many quick ones do.
void test_clock_not_frames(ui::Font& f) {
    Phone quick(f), slow(f);
    for (Phone* p : {&quick, &slow}) {
        p->unlock(); p->wait(1);
        p->shell.pointer_down(p->find("Phone").centre()); p->wait(0.6f); p->shell.pointer_up(); p->wait(1);
        p->press(p->find("Change size").centre());
    }
    for (int i = 0; i < 9; ++i) quick.shell.advance(0.15f / 9);
    slow.shell.advance(0.15f);
    for (const Element& e : quick.shell.elements()) {
        const Rect other = slow.find(e.name);
        CHECK(std::fabs(e.area.x - other.x) < 1 && std::fabs(e.area.y - other.y) < 1 && std::fabs(e.area.w - other.w) < 1);
    }
}
// Whatever follows a finger moves exactly as far as the finger does.
void test_finger_tracking(ui::Font& f) {
    Phone lock(f);
    lock.shell.set_reduce_motion(true); lock.wait(0.2f);
    const ui::Surface rest = lock.shot();
    lock.drag({200, 700}, {200, 500}, 0.3f);
    const ui::Surface pushed = lock.shot();
    int off = 0;
    for (int y = 40; y < 140; ++y) for (int x = 0; x < static_cast<int>(kWidth); ++x) off += pushed.row(y)[x] != rest.row(y + 200)[x];
    CHECK(off == 0); // the lock screen is 200 higher, like the finger

    Phone p(f);
    p.unlock(); p.wait(1);
    const Rect before = p.find("Phone");
    p.shell.pointer_down(before.centre()); p.wait(0.6f);
    p.shell.pointer_move(before.centre() + Vec2{37, 53}); p.shell.advance(kFrame);
    const Rect carried = p.find("Phone");
    CHECK(std::fabs(carried.x - before.x - 37) < 0.01f && std::fabs(carried.y - before.y - 53) < 0.01f);
    p.release();
}
// A touch stops a page where it is; letting go finishes the turn.
void test_interrupt(ui::Font& f) {
    Phone p(f);
    p.unlock(); p.wait(1);
    p.press(p.find("All apps").centre());
    for (int i = 0; i < 5; ++i) p.shell.advance(kFrame);
    p.shell.pointer_down({200, 400});
    p.shell.advance(kFrame);
    const ui::Surface caught = p.shot();
    p.wait(0.25f);
    CHECK(differences(caught, p.shot()) < 390 * 844 / 20); // only the wallpaper moved
    p.shell.pointer_up(); p.wait(1);
    CHECK(p.shell.view() == View::list && p.find("Notes").w > 0);
}
// ---------------------------------------------------------------- app drawer
// The app names in the drawer, top to bottom, and its group headings.
std::vector<std::string> drawer(const Phone& p) {
    std::vector<std::pair<float, std::string>> rows;
    for (const Element& e : p.shell.elements()) {
        if (e.name == "Back" || e.name == "Start" || e.name == "All apps" || e.name == "Search field" || e.name == "Quick settings" || e.name.starts_with("Sort by")) continue;
        rows.push_back({e.area.y, e.name});
    }
    std::ranges::sort(rows);
    std::vector<std::string> names;
    for (auto& r : rows) names.push_back(std::move(r.second));
    return names;
}
bool heading(const std::string& row) { return row.starts_with("Letters, ") || row == "Recent" || row == "Most used" || row == "Not opened yet"; }
std::vector<std::string> apps_only(std::vector<std::string> rows) { std::erase_if(rows, heading); return rows; }
void open_from_drawer(Phone& p, const char* name) {
    p.tap(p.find("All apps").centre());
    p.shell.type(name); p.wait(0.5f);
    p.tap(p.find(name).centre());
    CHECK(p.shell.view() == View::app);
    p.shell.back(); p.wait(1);
    p.shell.back(); p.wait(1);
    CHECK(p.shell.view() == View::start);
}
void test_drawer_order(ui::Font& f) {
    Phone p(f);
    p.unlock(); p.wait(1);
    p.tap(p.find("All apps").centre());
    CHECK(p.find("Sort by name, selected").w > 0);
    auto rows = drawer(p);
    CHECK(rows.size() > 3 && rows[0] == "Letters, B" && rows[1] == "Browser"); // grouped under letters
    const auto by_name = apps_only(rows);
    CHECK(by_name.size() == 14 && std::ranges::is_sorted(by_name));
    p.shell.back(); p.wait(1);

    open_from_drawer(p, "Notes");
    open_from_drawer(p, "Notes");
    open_from_drawer(p, "Settings");
    p.tap(p.find("All apps").centre());
    p.tap(p.find("Sort by recent").centre());
    rows = drawer(p);
    CHECK(rows.size() > 4 && rows[0] == "Recent" && rows[1] == "Settings" && rows[2] == "Notes" && rows[3] == "Not opened yet");
    auto apps = apps_only(rows);
    CHECK(apps.size() == 14 && std::is_sorted(apps.begin() + 2, apps.end()));
    CHECK(p.find("Sort by recent, selected").w > 0 && p.find("Sort by name, selected").w == 0);
    p.tap(p.find("Sort by use").centre());
    rows = drawer(p);
    CHECK(rows.size() > 3 && rows[0] == "Most used" && rows[1] == "Notes" && rows[2] == "Settings");
    p.shell.back(); p.wait(1);
    p.tap(p.find("All apps").centre());
    CHECK(p.find("Sort by use, selected").w > 0); // the choice stays
    p.tap(p.find("Sort by name").centre());
    CHECK(apps_only(drawer(p)) == by_name);
}
void test_search_ranking(ui::Font& f) {
    Shell shell(f, {{.id = 1, .name = "Sound Recorder"}, {.id = 2, .name = "Recorder"}, {.id = 3, .name = "Audio Recorder"}, {.id = 4, .name = "Precise"}}, kWidth, kHeight);
    shell.set_reduce_motion(true);
    shell.pointer_down({200, 700}); shell.pointer_move({200, 100}); shell.advance(kFrame); shell.pointer_up(); shell.advance(kFrame);
    shell.type("rec"); shell.advance(kFrame);
    std::vector<std::pair<float, std::string>> rows;
    for (const Element& e : shell.elements()) if (e.name.find("Re") != std::string::npos || e.name == "Precise") rows.push_back({e.area.y, e.name});
    std::ranges::sort(rows);
    // Names that begin with what was typed come first; the middle of a word does not count.
    CHECK(rows.size() == 3 && rows[0].second == "Recorder" && rows[1].second == "Audio Recorder" && rows[2].second == "Sound Recorder");
}
void test_drawer_motion(ui::Font& f) {
    Phone p(f);
    p.unlock(); p.wait(1);
    auto travel = [&](const char* button) {
        p.press(p.find(button).centre());
        std::vector<ui::Surface> frames;
        for (int i = 0; i < 40; ++i) { p.shell.advance(kFrame); p.shell.advance(kFrame); frames.push_back(p.shot()); }
        int moving_frames = 0;
        for (std::size_t i = 1; i < frames.size(); ++i) moving_frames += differences(frames[i - 1], frames[i], {0, 40, kWidth, 740}) > 3000;
        CHECK(moving_frames >= 6); // it slides; it does not jump
    };
    travel("All apps");
    CHECK(p.shell.view() == View::list);
    travel("Start");
    CHECK(p.shell.view() == View::start);
    // The drawer comes in exactly as far as the finger has gone.
    p.drag({380, 400}, {180, 400}, 0.3f);
    const ui::Surface held = p.shot();
    const float edge = 20 + kWidth - 200, middle = 90; // the search field's left side
    CHECK(pixel(held, edge + 1, middle) == 0xffffffffu && pixel(held, edge - 2, middle) != 0xffffffffu);
    p.release();
}
// ---------------------------------------------------------------- tiles
void test_tiles_take_turns(ui::Font& f) {
    Phone p(f);
    p.unlock(); p.wait(3);
    std::vector<Rect> faces; // every opaque tile on the screen
    for (const char* name : {"Phone", "Messages", "Calendar", "Files", "Calculator", "Notes", "Browser", "Settings", "Photos"})
        if (const Rect r = p.find(name); r.w > 0 && r.y < kHeight - 60) faces.push_back(r.inset(6));
    ui::Surface last = p.shot();
    int turns = 0, most = 0;
    for (int i = 0; i < 300; ++i) {
        p.wait(0.09f);
        const ui::Surface now = p.shot();
        int changed = 0;
        for (const Rect r : faces) changed += differences(last, now, {r.x, r.y, r.w, std::min(r.h, kHeight - 52 - r.y)}) > 0;
        turns += changed; most = std::max(most, changed);
        last = now;
    }
    CHECK(turns > 10);
    CHECK(most == 1); // they never all move at once
}
void test_tile_looks(ui::Font& f) {
    Phone p(f);
    p.shell.set_reduce_motion(true);
    p.unlock(); p.wait(1);
    auto corner = [&](const char* name, float inset) { const Rect r = p.find(name); return pixel(p.shot(), r.x + inset, r.y + inset); };
    CHECK(corner("Phone", 4) == 0xff6d45e6u);    // normal: the accent, violet unless changed
    CHECK(corner("Messages", 4) == 0xffffffffu); // something new: white
    p.shell.update({.id = preview::kNotes, .state = Attention::stopped});
    CHECK(corner("Notes", 1) == 0xffffffffu && corner("Notes", 8) == 0xff000000u); // stopped: outlined
    CHECK(p.find("Notes, stopped").w > 0);
    p.shell.update({.id = preview::kMessages, .state = Attention::fresh});
    CHECK(p.find("Messages, new").w > 0); // not told by colour alone
    p.press(p.find("Notes").centre());
    CHECK(p.shell.view() == View::app); // tapping it opens it again
    p.shell.back();
    p.shell.set_accent(ui::rgb(0x117744));
    CHECK(corner("Phone", 4) == 0xff117744u);
}
// How many frames after a touch are neither what was there nor what comes: the
// travel between the two.
int frames_between(Phone& p, Vec2 at_point) {
    const ui::Surface before = p.shot();
    p.shell.pointer_down(at_point);
    p.shell.advance(kFrame);
    p.shell.pointer_up();
    std::vector<ui::Surface> frames;
    for (int i = 0; i < 45; ++i) { p.shell.advance(kFrame); frames.push_back(p.shot()); }
    p.wait(1.5f);
    const ui::Surface after = p.shot();
    int count = 0;
    for (const ui::Surface& s : frames) count += differences(s, before) > 2000 && differences(s, after) > 2000;
    return count;
}
void test_app_motion(ui::Font& f) {
    Phone p(f);
    p.unlock(); p.wait(1);
    const Rect tile = p.find("Notes");
    CHECK(frames_between(p, tile.centre()) >= 6 && p.shell.view() == View::app); // it grows from its tile
    CHECK(frames_between(p, p.find("Back").centre()) >= 6 && p.shell.view() == View::start); // and goes back
    Phone still(f);
    still.shell.set_reduce_motion(true);
    still.unlock(); still.wait(1);
    CHECK(frames_between(still, tile.centre()) == 0 && still.shell.view() == View::app);
}
void test_tilt(ui::Font& f) {
    for (const bool reduced : {false, true}) {
        Phone p(f);
        p.shell.set_reduce_motion(reduced);
        p.unlock(); p.wait(1.5f);
        const Rect r = p.find("Notes");
        const ui::Surface rest = p.shot();
        p.shell.pointer_down({r.x + 6, r.y + 6}); // near a corner
        p.shell.advance(kFrame);
        const ui::Surface first = p.shot();
        for (int i = 0; i < 12; ++i) p.shell.advance(kFrame);
        const ui::Surface held = p.shot();
        p.shell.pointer_cancel();
        CHECK(differences(rest, held, r) > 500); // it leans
        // ... on the way there frame by frame, or at once under reduce motion.
        CHECK(reduced ? differences(first, held, r) == 0 : differences(first, held, r) > 200);
    }
}
void test_tile_stays_inside(ui::Font& f) {
    Phone p(f);
    p.shell.set_reduce_motion(true);
    p.unlock(); p.wait(1);
    const ui::Surface before = p.shot();
    const Rect r = p.find("Notes");
    App bad{.id = preview::kNotes, .faces = {{std::string(5000, 'W'), std::string(5000, 'j'), std::string(100, '8')}}, .count = 999999};
    p.shell.update(bad);
    p.wait(1);
    const ui::Surface after = p.shot();
    CHECK(differences(before, after, r) > 0);
    CHECK(differences(before, after) == differences(before, after, {r.x, r.y, r.w + 1, r.h + 1}));
}
// ---------------------------------------------------------------- the design
// Positions from the design board for Start: 390 by 844.
bool at(Rect r, float x, float y, float w, float h) { return std::fabs(r.x - x) < 1.5f && std::fabs(r.y - y) < 1.5f && std::fabs(r.w - w) < 1.5f && std::fabs(r.h - h) < 1.5f; }
void test_design_layout(ui::Font& f) {
    Phone p(f);
    p.shell.set_reduce_motion(true);
    p.unlock(); p.wait(1);
    CHECK(at(p.find("Phone"), 14, 42, 176, 176));
    CHECK(at(p.find("Messages"), 200, 42, 176, 176));
    CHECK(at(p.find("Calendar"), 14, 228, 362, 176));
    CHECK(at(p.find("Files"), 14, 414, 83, 83) && at(p.find("Calculator"), 107, 414, 83, 83));
    CHECK(at(p.find("Notes"), 200, 414, 176, 176));
    CHECK(at(p.find("Browser"), 14, 507, 83, 83) && at(p.find("Settings"), 107, 507, 83, 83));
    CHECK(at(p.find("Photos"), 14, 600, 362, 176));
    CHECK(pixel(p.shot(), 7, 400) == 0xff000000u); // black behind the tiles
}
// A locked phone shows the clock, the next event and what is waiting.
void test_lock_screen(ui::Font& f) {
    Phone p(f);
    p.shell.set_reduce_motion(true);
    p.shell.advance(kFrame);
    const ui::Surface shown = p.shot();
    p.shell.update({.id = preview::kMessages, .count = 0});
    p.shell.advance(kFrame);
    CHECK(differences(shown, p.shot(), {0, 760, 200, 40}) > 0); // the count went away
    CHECK(differences(shown, p.shot(), {0, 0, kWidth, 300}) == 0);
    CHECK(p.shell.elements().size() == 1);
}
void test_stopped(ui::Font& f) {
    Phone p(f);
    p.shell.set_reduce_motion(true);
    p.unlock(); p.wait(1);
    p.tap(p.find("Notes").centre());
    p.shell.type("tea");
    p.shell.session().crash(preview::kNotes);
    p.wait(0.5f);
    CHECK(p.shell.view() == View::start); // the app left the screen
    const Rect r = p.find("Notes, stopped");
    CHECK(r.w > 0 && pixel(p.shot(), r.x + 1, r.y + 1) == 0xffffffffu && pixel(p.shot(), r.x + 8, r.y + 8) == 0xff000000u);
    CHECK(p.shell.session().app(preview::kNotes)->saved.starts_with("Saved at "));
    p.tap(r.centre());
    CHECK(p.shell.view() == View::app);
    p.shell.home(); p.wait(1);
    CHECK(p.find("Notes, stopped").w == 0 && p.find("Notes").w > 0);
}
void test_panel(ui::Font& f) {
    Phone p(f);
    p.unlock(); p.wait(1);
    p.drag({200, 10}, {200, 600}); p.release();
    CHECK(p.shell.view() == View::panel);
    CHECK(at(p.find("Wi-Fi, on"), 20, 46, 80, 84) && at(p.find("Bluetooth, off"), 110, 46, 80, 84));
    p.tap(p.find("Bluetooth, off").centre());
    CHECK(p.shell.device().bluetooth && p.find("Bluetooth, on").w > 0);
    p.tap(p.find("Flight mode, off").centre());
    CHECK(p.shell.device().flight && !p.shell.device().wifi && !p.shell.device().bluetooth);
    p.tap(p.find("Flight mode, on").centre());
    CHECK(!p.shell.device().flight && p.shell.device().wifi);
    p.tap(p.find("Rotate, on").centre());
    CHECK(!p.shell.device().rotate);
    const float before = p.shell.device().brightness;
    p.drag({100, 191}, {330, 191}); p.release();
    CHECK(before < 0.7f && p.shell.device().brightness > 0.85f && p.shell.view() == View::panel);
    CHECK(p.find("From Meera").w > 0 && p.find("From Backup finished").w > 0);
    p.tap(p.find("From Meera").centre());
    CHECK(p.shell.view() == View::app); // the app that said it
    p.shell.home(); p.wait(1);
    p.tap({200, 18}); // tapping the status bar opens it too
    CHECK(p.shell.view() == View::panel);
    p.tap(p.find("Clear all").centre());
    CHECK(p.find("From Meera").w == 0 && p.shell.session().notices().empty());
    CHECK(p.find("Messages, ").w == 0 || p.shell.session().app(preview::kMessages)->count == 0);
    p.drag({200, 780}, {200, 200}); p.release();
    CHECK(p.shell.view() == View::start && p.find("Messages, 2 new").w == 0);
    p.shell.open_panel(); p.wait(1);
    p.shell.back(); p.wait(1);
    CHECK(p.shell.view() == View::start);
}
void test_switcher(ui::Font& f) {
    Phone p(f);
    p.unlock(); p.wait(1);
    for (const char* name : {"Files", "Photos", "Notes"}) { p.tap(p.find(name).centre()); p.shell.home(); p.wait(1); }
    p.shell.pointer_down(p.find("Back").centre()); p.wait(0.6f); p.shell.pointer_up(); p.wait(1); // hold Back
    CHECK(p.shell.view() == View::switcher);
    const Rect notes = p.find("Notes, open"), photos = p.find("Photos, asleep"), files = p.find("Files, asleep");
    CHECK(notes.w > 0 && photos.w > 0 && files.w > 0 && notes.y < photos.y && photos.y < files.y); // latest first
    p.tap(p.find("Close Photos").centre());
    CHECK(p.find("Photos, asleep").w == 0 && p.shell.session().running().size() == 2);
    p.tap(p.find("Files, asleep").centre());
    CHECK(p.shell.view() == View::app && p.shell.session().running().front() == preview::kFiles);
    p.shell.home(); p.wait(1);
    p.shell.open_switcher(); p.wait(1);
    p.tap(p.find("Close Files").centre()); p.tap(p.find("Close Notes").centre());
    CHECK(p.shell.session().running().empty() && p.shell.view() == View::switcher);
    p.shell.back(); p.wait(1);
    CHECK(p.shell.view() == View::start);
}
// The apps run inside the shell: they get the touches, the keys and Back.
void test_apps_inside(ui::Font& f) {
    Phone p(f);
    p.unlock(); p.wait(1);
    p.tap(p.find("Settings").centre());
    CHECK(p.shell.view() == View::app && p.find("Wi-Fi").w > 0);
    p.tap(p.find("Wi-Fi").centre());
    p.tap(p.find("Wi-Fi, on").centre());
    CHECK(!p.shell.device().wifi);
    p.tap(p.find("Back").centre());
    CHECK(p.shell.view() == View::app && p.find("Bluetooth").w > 0); // back inside the app first
    p.tap(p.find("Back").centre());
    CHECK(p.shell.view() == View::start);
    p.tap(p.find("Calculator").centre());
    p.shell.type("7*6="); p.wait(0.5f);
    CHECK(p.find("7").w > 0);
    p.shell.home(); p.wait(1);
    // Uninstalling an app takes its tile and its row with it.
    p.shell.session().uninstall(preview::kNotes);
    p.wait(1);
    CHECK(p.find("Notes").w == 0 && !p.shell.grid().find(preview::kNotes) && sound(p.shell.grid()));
    p.tap(p.find("All apps").centre());
    CHECK(p.find("Notes").w == 0);
}
void test_search_everywhere(ui::Font& f) {
    Phone p(f);
    p.unlock(); p.wait(1);
    p.tap(p.find("All apps").centre());
    p.tap(p.find("Search field").centre());
    CHECK(p.find("q").w > 0); // the keyboard came up
    for (const char* key : {"b", "l", "u"}) p.tap(p.find(key).centre());
    CHECK(p.shell.search() == "blu" && p.find("Bluetooth, in Settings").w > 0);
    for (int i = 0; i < 3; ++i) p.shell.backspace();
    p.shell.type("lease"); p.wait(0.5f);
    CHECK(p.find("Lease renewal.pdf, in Files").w > 0);
    p.tap(p.find("Lease renewal.pdf, in Files").centre());
    CHECK(p.shell.view() == View::app && p.find("Lease renewal.pdf").w > 0);
}
void test_keyboard_focus(ui::Font& f) {
    Phone p(f);
    p.shell.set_reduce_motion(true);
    p.shell.key(Key::enter); p.wait(0.5f);
    CHECK(p.shell.view() == View::start); // Enter unlocks
    const ui::Surface plain = p.shot();
    p.shell.key(Key::down);
    CHECK(differences(plain, p.shot()) > 100); // the highlight is drawn
    p.shell.key(Key::enter); p.wait(0.5f);
    CHECK(p.shell.view() == View::app);
    p.shell.back(); p.wait(0.5f);
    for (int i = 0; i < 60; ++i) { p.shell.key(static_cast<Key>(i % 4)); p.wait(0.05f); CHECK(sound(p.shell.grid())); }
}
void test_pin(ui::Font& f) {
    int tries = 0;
    policy::Guard guard([&tries](std::string_view pin) { ++tries; return pin == "4826"; });
    Phone p(f);
    p.shell.set_reduce_motion(true);
    p.shell.set_guard(&guard, 9);
    p.unlock(); p.wait(0.5f);
    CHECK(p.shell.view() == View::lock && p.find("Digit 0").w > 0); // a PIN is asked for
    p.shell.home(); p.shell.type("n"); p.shell.open_panel(); p.shell.open_switcher(); p.wait(0.5f);
    CHECK(p.shell.view() == View::lock);
    auto enter = [&](const char* digits) { for (const char* d = digits; *d; ++d) p.tap(p.find(std::string("Digit ") + *d).centre()); p.tap(p.find("Unlock").centre()); };
    for (int i = 0; i < 5; ++i) enter("1111");
    CHECK(tries == 5 && p.shell.view() == View::lock);
    enter("4826");
    CHECK(tries == 5 && p.shell.view() == View::lock); // not even looked at yet
    p.wait(31);
    enter("4826");
    CHECK(p.shell.view() == View::start);
    p.shell.lock(); p.wait(0.5f);
    p.unlock(); p.wait(0.5f);
    CHECK(p.shell.view() == View::lock); // asked again after every lock
}
// Larger text stays inside its tile and its screen.
void test_text_size(ui::Font& f) {
    Phone p(f);
    p.shell.set_reduce_motion(true);
    p.unlock(); p.wait(1);
    const ui::Surface small = p.shot();
    p.shell.device().text_scale = 1.3f;
    p.wait(0.5f);
    CHECK(differences(small, p.shot()) > 500);
    CHECK(differences(small, p.shot(), {0, 36, 13, 750}) == 0);
    CHECK(at(p.find("Phone"), 14, 42, 176, 176)); // text grows, tiles do not move
}
// ---------------------------------------------------------------- wallpaper
// The apps reach the rest of the phone: tiles, notices, Photos and the speaker.
void test_new_apps(ui::Font& f) {
    using preview::kPhone, preview::kMessages, preview::kCalendar, preview::kCamera, preview::kPhotos, preview::kMusic, preview::kVideos;
    Phone p(f);
    auto& s = p.shell.session();
    const auto open = [&](int id) { s.ask_to_open(id); p.wait(1.2f); };
    const auto press = [&](std::string_view name) {
        const Rect r = p.find(name);
        if (r.w <= 0) { std::printf("  nothing called %.*s\n", static_cast<int>(name.size()), name.data()); return false; }
        p.tap(r.centre());
        return true;
    };
    for (const int id : {kPhone, kMessages, kCalendar, kCamera, kMusic, kVideos}) CHECK(s.program(id) != nullptr);
    p.unlock();
    // A text arrives: the tile and a notice say so, and reading it clears the count.
    const std::size_t notices = s.notices().size();
    CHECK(s.app(kMessages)->count == 2);
    p.sample.line().deliver("555-0103", "Call me when you can");
    p.wait(0.5f);
    CHECK(s.notices().size() == notices + 1 && s.notices().front().title == "Dad");
    CHECK(s.app(kMessages)->count == 3 && s.app(kMessages)->faces.front().title == "Dad");
    open(kMessages);
    CHECK(press("Dad, 1 new") && s.app(kMessages)->count == 2);
    // A call rings while the phone is in use: Phone comes to the front.
    p.shell.home();
    p.wait(1);
    p.sample.line().ring("555-0101");
    p.wait(1.5f);
    CHECK(s.running().front() == kPhone && p.shell.view() == View::app && p.find("Answer").w > 0);
    CHECK(s.notices().front().title == "Incoming call" && press("Decline"));
    CHECK(p.sample.line().call() == parama::apps::Line::Call::none && s.app(kPhone)->count == 1);
    // While locked it stays locked, and the missed call is counted.
    p.shell.lock();
    p.wait(1);
    p.sample.line().ring("555-0101");
    p.wait(1);
    CHECK(p.shell.view() == View::lock && s.notices().front().title == "Incoming call");
    p.wait(preview::PracticeLine::kGivesUp + 1);
    CHECK(s.notices().front().title == "Missed call" && s.notices().front().body == "Meera" && s.app(kPhone)->count == 2);
    p.unlock();
    open(kPhone);
    CHECK(press("Recent"));
    p.draw(); // the calls are looked at
    p.wait(0.1f);
    CHECK(s.app(kPhone)->count == 0);
    // The calendar tile follows the calendar.
    CHECK(s.app(kCalendar)->faces.front().title == "Standup call");
    CHECK(p.sample.calendar().add({2026, 12, 23}, 23 * 60 + 30, "Water the plants"));
    p.wait(0.2f);
    CHECK(s.app(kCalendar)->faces.front().title == "Water the plants");
    // A picture taken is in Photos.
    const std::size_t photos = p.sample.photos().count();
    open(kCamera);
    CHECK(press("Take a photo") && p.sample.photos().count() == photos + 1);
    CHECK(press("Photos") && s.running().front() == kPhotos);
    // Music goes on with the screen off, and closing or removing the app stops it.
    open(kMusic);
    CHECK(press(p.sample.music().contents().front()) && p.sample.music().playing() && p.shell.device().sounding);
    p.shell.power();
    CHECK(p.shell.next_frame_in() <= 0.05f);
    const std::size_t heard = p.speaker.heard();
    p.wait(1);
    CHECK(p.speaker.heard() > heard + 22050);
    p.shell.power();
    p.unlock();
    s.stop(kMusic);
    p.wait(0.2f);
    CHECK(!p.sample.music().playing() && !p.shell.device().sounding && p.speaker.queued() == 0);
    open(kVideos);
    CHECK(p.find("Sunrise").w > 0);
    p.press(p.find("Sunrise").centre()); // no waiting: it pauses if it is never drawn
    for (int i = 0; i < 60; ++i) { p.wait(kFrame); p.draw(); }
    CHECK(p.sample.videos().playing() && p.sample.videos().frame() >= 8);
    p.shell.home();
    p.wait(2);
    CHECK(!p.sample.videos().playing()); // nobody is watching
    open(kMusic);
    CHECK(press(p.sample.music().contents().front()) && p.shell.device().sounding);
    s.uninstall(kMusic);
    p.wait(0.5f);
    CHECK(!p.shell.device().sounding && p.speaker.queued() == 0 && !s.app(kMusic));
}
void test_wallpaper(ui::Font& f) {
    Phone p(f);
    p.shell.set_reduce_motion(true);
    p.shell.set_scene(Scene::hills);
    std::vector<ui::Surface> seen;
    for (const float hour : {6.0f, 12.0f, 18.4f, 23.0f}) { p.shell.set_time(hour, "12:00", "Day"); p.shell.advance(kFrame); seen.push_back(p.shot()); }
    for (std::size_t i = 0; i + 1 < seen.size(); ++i) CHECK(differences(seen[i], seen[i + 1], {0, 40, kWidth, 300}) > 1000); // follows the time of day
    seen.clear();
    for (int i = 0; i < kScenes; ++i) { p.shell.set_scene(static_cast<Scene>(i)); p.shell.advance(kFrame); seen.push_back(p.shot()); }
    for (std::size_t i = 0; i < seen.size(); ++i) for (std::size_t j = i + 1; j < seen.size(); ++j) CHECK(differences(seen[i], seen[j]) > 1000);
    p.shell.set_scene(Scene::hills);
    p.shell.device().start_wallpaper = true;
    p.unlock(); p.wait(1);
    const ui::Surface top = p.shot();
    p.drag({200, 600}, {200, 400}); p.release();
    CHECK(differences(top, p.shot(), {0, 100, 13, 600}) > 100); // the view shifts as you scroll

    Phone live(f);
    live.shell.set_scene(Scene::hills);
    live.shell.device().start_wallpaper = true;
    live.unlock(); live.wait(3);
    float longest = 0;
    for (int i = 0; i < 120; ++i) { live.shell.advance(kFrame); longest = std::max(longest, live.shell.next_frame_in()); }
    CHECK(longest >= 1.0f / 31 && longest <= 1.0f / 9); // a low frame rate
    // Stopped: the sky beside the tiles holds still and the phone can sleep.
    auto frozen = [&] {
        const ui::Surface a = live.shot();
        float sleep = 0;
        for (int i = 0; i < 180; ++i) { live.shell.advance(kFrame); sleep = std::max(sleep, live.shell.next_frame_in()); }
        return sleep > 0.5f && differences(a, live.shot(), {0, 40, 13, 700}) == 0;
    };
    live.shell.set_battery_saver(true);
    CHECK(frozen());
    live.shell.set_battery_saver(false);
    CHECK(!frozen());
    live.shell.set_screen_on(false);
    CHECK(std::isinf(live.shell.next_frame_in()));
    live.shell.set_screen_on(true);
    CHECK(!std::isinf(live.shell.next_frame_in()));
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
    p.shell.device().start_wallpaper = true;
    for (const auto& [scene, name] : {std::pair{Scene::picture, "resting, picture"}, std::pair{Scene::hills, "resting, hills"}, std::pair{Scene::sea, "resting, sea"}, std::pair{Scene::lights, "resting, northern lights"}, std::pair{Scene::city, "resting, city"}}) {
        p.shell.set_scene(scene); p.wait(1.5f);
        run(name, [](int) {});
    }
    p.shell.pointer_down({200, 700});
    run("scrolling", [&](int i) { p.shell.pointer_move({200, 700 - 4.0f * static_cast<float>(i)}); });
    p.shell.pointer_up(); p.wait(1); p.shell.home(); p.wait(1);
    p.shell.pointer_down(p.find("Phone").centre()); p.wait(0.05f); p.shell.pointer_up();
    run("opening an app", [&](int i) { if (i == 60) p.shell.back(); });
    // The apps that draw a new picture every frame or two.
    auto open = [&](int id) { p.shell.home(); p.wait(1); p.shell.session().ask_to_open(id); p.wait(1.5f); };
    open(preview::kCamera);
    run("camera viewfinder", [](int) {});
    open(preview::kVideos);
    p.sample.videos().show("Sunrise");
    run("video playing", [](int) {});
    open(preview::kMusic);
    p.sample.music().play(0);
    p.sample.music().show(p.sample.music().contents().front());
    run("music playing", [](int) {});
    open(preview::kMessages);
    p.sample.messages().show("Meera");
    run("a conversation", [](int) {});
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
    test_reduce_motion(*font);
    test_clock_not_frames(*font);
    test_finger_tracking(*font);
    test_interrupt(*font);
    test_drawer_order(*font);
    test_search_ranking(*font);
    test_drawer_motion(*font);
    test_design_layout(*font);
    test_lock_screen(*font);
    test_stopped(*font);
    test_panel(*font);
    test_switcher(*font);
    test_apps_inside(*font);
    test_search_everywhere(*font);
    test_keyboard_focus(*font);
    test_pin(*font);
    test_text_size(*font);
    test_tiles_take_turns(*font);
    test_tile_looks(*font);
    test_tile_stays_inside(*font);
    test_app_motion(*font);
    test_tilt(*font);
    test_gestures(*font);
    test_side_buttons(*font);
    test_new_apps(*font);
    test_wallpaper(*font);
    test_monkey(*font, argc > 2 ? std::atoi(argv[2]) : 4000);
    if (failures == 0) std::printf("PASS  Start screen\n");
    return failures == 0 ? 0 : 1;
}
