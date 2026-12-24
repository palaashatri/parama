// The desktop shell: one running app in either shell, windows, the taskbar and
// the Start menu.
#include <algorithm>
#include <cmath>
#include <random>
#include "check.hpp"
#include "sample.hpp"
#include "tape_speaker.hpp"
using namespace parama;
using namespace parama::ui;
using namespace parama::desktop;
using preview::kCalculator, preview::kNotes, preview::kFiles, preview::kCamera, preview::kPhone, preview::kSettings, preview::kClock;
namespace {
constexpr float kWidth = 1440, kHeight = 900;
struct Desk {
    preview::Sample sample; // the programs outlive the session
    start::Session session;
    Desktop desk;
    Surface frame;
    explicit Desk(Font& f, float w = kWidth, float h = kHeight) : session(preview::sample_apps()), desk(f, session, w, h) {
        sample.install(session);
        preview::sample_desktop(desk);
        session.device.clock = "22:48";
    }
    void wait(float seconds) { for (float t = 0; t < seconds; t += kFrame) desk.advance(kFrame); }
    void click(Vec2 p) { desk.pointer_down(p); wait(0.05f); desk.pointer_up(); wait(0.8f); }
    void drag(Vec2 from, Vec2 to) {
        desk.pointer_down(from);
        for (int i = 1; i <= 8; ++i) { desk.pointer_move(from + (to - from) * (static_cast<float>(i) / 8)); desk.advance(kFrame); }
        desk.pointer_up();
        wait(0.8f);
    }
    const Surface& shot() { desk.draw(frame); return frame; }
    bool has(std::string_view name) const {
        return std::ranges::any_of(desk.elements(), [&](const Element& e) { return e.name == name; });
    }
    Rect area(std::string_view name) const {
        for (const Element& e : desk.elements()) if (e.name == name) return e.area;
        return {};
    }
    bool press(std::string_view name) {
        const Rect r = area(name);
        if (r.w <= 0) return false;
        click(r.centre());
        return true;
    }
    bool running(int app) const { return std::ranges::find(session.running(), app) != session.running().end(); }
};
bool near(float a, float b, float by = 1.5f) { return std::fabs(a - b) <= by; }
bool same(Rect a, Rect b) { return near(a.x, b.x) && near(a.y, b.y) && near(a.w, b.w) && near(a.h, b.h); }

void test_board(Font& f) {
    Desk d(f);
    preview::sample_windows(d.desk);
    d.wait(1);
    CHECK((d.desk.windows() == std::vector<int>{kFiles, kCalculator, kNotes}) && d.desk.focused() == kNotes);
    CHECK(same(d.desk.frame(kFiles), {70, 60, 700, 470}));
    CHECK(d.running(kFiles) && d.running(kNotes) && d.running(kCalculator));
    // The taskbar keeps the order in which they were opened.
    CHECK(near(d.area("Files, open window").x, 68, 2) && near(d.area("Notes, current window").x, 173, 3) && near(d.area("Calculator, open window").x, 289, 4));
    CHECK(same(d.area("Start"), {0, 848, 64, 52}));
    CHECK(d.has("Close Notes") && d.has("Maximise Notes") && d.has("Minimise Notes"));
    // Both layouts are wide: the list of notes and the sidebar of places.
    CHECK(d.has("Lab questions"));
    d.desk.open(kFiles); d.wait(1);
    CHECK(d.has("Card"));
    d.desk.open(kNotes); d.wait(1);
    const Surface& s = d.shot();
    CHECK(pixel(s, 402, 374) == 0xff6d45e6u && pixel(s, 72, 62) == 0xff2a2a31u); // the current window is coloured
    CHECK(pixel(s, 5, 850) == 0xff000000u);
}
void test_one_instance(Font& f) {
    preview::Sample sample;
    start::Session session(preview::sample_apps());
    start::Shell phone(f, session, 390, 844);
    preview::sample_layout(phone);
    sample.install(session);
    auto wait = [&](auto& shell) { for (float t = 0; t < 1.2f; t += kFrame) shell.advance(kFrame); };
    phone.key(start::Key::enter); wait(phone);
    session.ask_to_open(kNotes); wait(phone);
    CHECK(phone.view() == start::View::app);
    phone.type("xyz"); wait(phone);
    const std::string written = sample.notes().body();
    CHECK(written.ends_with("xyz"));
    const std::size_t notes = sample.notes().count();
    Desktop desk(f, session, kWidth, kHeight);
    desk.adopt(); wait(desk);
    CHECK(desk.focused() == kNotes && desk.windows().size() == 1);
    CHECK(sample.notes().body() == written && sample.notes().count() == notes); // not restarted
    desk.type("abc"); wait(desk);
    CHECK(sample.notes().body() == written + "abc");
}
void test_locked(Font& f) {
    preview::Sample sample;
    start::Session session(preview::sample_apps());
    start::Shell phone(f, session, 390, 844);
    sample.install(session);
    policy::Guard guard([](std::string_view typed) { return typed == "2580"; });
    phone.set_guard(&guard, 1);
    Desktop desk(f, session, kWidth, kHeight);
    preview::sample_desktop(desk);
    auto wait = [&] { for (float t = 0; t < 1.2f; t += kFrame) { phone.advance(kFrame); desk.advance(kFrame); } };
    auto click = [&](Vec2 p) { desk.pointer_down(p); desk.pointer_up(); wait(); };
    // The phone starts locked, so the monitor shows nothing of it.
    CHECK(session.locked);
    desk.open(kNotes); desk.set_menu(true); wait();
    CHECK(desk.windows().empty() && !desk.menu() && desk.elements().empty());
    phone.key(start::Key::enter); phone.type("1111\n"); wait();
    CHECK(session.locked); // a wrong PIN
    phone.type("2580\n"); wait();
    CHECK(!session.locked);
    desk.open(kNotes); wait();
    Surface open, shut;
    desk.draw(open);
    const std::string written = sample.notes().body();
    CHECK(desk.windows().size() == 1 && pixel(open, 92, 42) == 0xff6d45e6u);
    phone.lock(); wait();
    CHECK(session.locked && desk.elements().empty());
    desk.type("abc"); desk.backspace(); desk.back(); desk.key(start::Key::down); desk.key(start::Key::enter);
    click({200, 200}); click({30, 870}); click({600, 60});
    CHECK(sample.notes().body() == written && !desk.menu());
    desk.draw(shut);
    CHECK(pixel(shut, 92, 42) != 0xff6d45e6u && !desk.moving() && std::isinf(desk.next_frame_in()));
    phone.key(start::Key::enter); phone.type("2580\n"); wait();
    CHECK((desk.windows() == std::vector<int>{kNotes}) && sample.notes().body() == written);
}
// Sound is kept coming with its window out of sight, and ends with its window.
void test_sound(Font& f) {
    preview::TapeSpeaker speaker;
    preview::Sample sample;
    start::Session session(preview::sample_apps());
    sample.install(session, &speaker);
    Desktop desk(f, session, kWidth, kHeight);
    preview::sample_desktop(desk);
    auto wait = [&](float seconds) { for (float t = 0; t < seconds; t += kFrame) { speaker.play(kFrame); desk.advance(kFrame); } };
    desk.open(preview::kMusic);
    wait(1);
    sample.music().play(0);
    wait(0.2f);
    CHECK(desk.next_frame_in() <= 0.05f);
    desk.minimise(preview::kMusic);
    wait(1);
    const std::size_t heard = speaker.heard();
    CHECK(desk.next_frame_in() <= 0.05f);
    session.locked = true;
    wait(0.5f);
    CHECK(desk.next_frame_in() <= 0.05f && speaker.heard() > heard);
    session.locked = false;
    desk.open(preview::kMusic);
    wait(0.5f);
    desk.close(preview::kMusic);
    wait(0.5f);
    CHECK(!sample.music().playing() && speaker.queued() == 0 && !session.device.sounding);
}
void test_back_to_phone(Font& f) {
    preview::Sample sample;
    start::Session session(preview::sample_apps());
    start::Shell phone(f, session, 390, 844);
    preview::sample_layout(phone);
    sample.install(session);
    auto wait = [&](auto& shell) { for (float t = 0; t < 1.2f; t += kFrame) shell.advance(kFrame); };
    phone.key(start::Key::enter); wait(phone);
    session.ask_to_open(kNotes); wait(phone);
    Desktop desk(f, session, kWidth, kHeight);
    desk.adopt(); wait(desk);
    wait(phone);
    CHECK(phone.view() == start::View::app); // still open on both
    desk.close(kNotes); wait(desk);
    wait(phone);
    CHECK(phone.view() == start::View::start); // ended on the monitor, gone from the phone
}
void test_windows(Font& f) {
    Desk d(f);
    preview::sample_windows(d.desk);
    d.wait(1);
    d.drag({1150, 101}, {950, 151});
    CHECK(same(d.desk.frame(kCalculator), {880, 130, 320, 480}) && d.desk.focused() == kCalculator);
    d.drag({950, 151}, {2000, -500}); // the title bar cannot leave the screen
    CHECK(d.desk.frame(kCalculator).y >= 0 && d.desk.frame(kCalculator).x <= kWidth - 100);
    d.drag({d.desk.frame(kCalculator).x + 30, d.desk.frame(kCalculator).y + 20}, {-900, 2000});
    CHECK(d.desk.frame(kCalculator).right() >= 100 && d.desk.frame(kCalculator).y <= kHeight - Desktop::kBar - Desktop::kTitle);
    // Resizing from the corner, down to a smallest size.
    d.press("Notes, current window"); // minimise
    d.press("Notes, minimised");
    const Rect before = d.desk.frame(kNotes);
    d.drag({before.right() - 5, before.bottom() - 5}, {before.right() + 95, before.bottom() + 15});
    CHECK(near(d.desk.frame(kNotes).w, before.w + 100) && near(d.desk.frame(kNotes).h, before.h + 20));
    d.drag({d.desk.frame(kNotes).right() - 5, d.desk.frame(kNotes).bottom() - 5}, {0, 0});
    CHECK(near(d.desk.frame(kNotes).w, Desktop::kMinWidth) && near(d.desk.frame(kNotes).h, Desktop::kMinHeight));
    // Maximise, and back to where it was.
    const Rect small = d.desk.frame(kNotes);
    CHECK(d.press("Maximise Notes") && d.desk.maximised(kNotes) && same(d.desk.frame(kNotes), {0, 0, kWidth, kHeight - Desktop::kBar}));
    CHECK(d.press("Restore Notes") && !d.desk.maximised(kNotes) && same(d.desk.frame(kNotes), small));
    // Twice on the title does the same.
    const Vec2 title{small.x + 60, small.y + 20};
    d.desk.pointer_down(title); d.desk.pointer_up(); d.wait(0.1f);
    d.desk.pointer_down(title); d.desk.pointer_up(); d.wait(1);
    CHECK(d.desk.maximised(kNotes));
    d.drag({700, 20}, {700, 220}); // pulling a maximised window off the top
    CHECK(!d.desk.maximised(kNotes) && d.desk.frame(kNotes).w == small.w && d.desk.frame(kNotes).y > 100);
    // The taskbar brings back, brings forward and hides.
    CHECK(d.press("Minimise Notes") && d.desk.minimised(kNotes) && d.desk.focused() != kNotes);
    CHECK(d.press("Notes, minimised") && !d.desk.minimised(kNotes) && d.desk.focused() == kNotes);
    CHECK(d.press("Files, open window") && d.desk.focused() == kFiles);
    CHECK(d.press("Files, current window") && d.desk.minimised(kFiles));
    CHECK(d.press("Close Notes") && d.desk.frame(kNotes).w == 0 && !d.running(kNotes) && !d.has("Notes, current window"));
    // A click in a window behind brings it forward.
    d.press("Files, minimised");
    d.press("Calculator, open window");
    d.desk.open(kNotes, {100, 500, 640, 300}); d.wait(1);
    d.click({75, 300}); // the edge of Files
    CHECK(d.desk.focused() == kFiles && d.desk.windows().back() == kFiles);
}
void test_content(Font& f) {
    Desk d(f);
    preview::sample_windows(d.desk);
    d.wait(1);
    d.press("Calculator, open window");
    CHECK(d.press("C") && d.press("7") && d.press("×") && d.press("6") && d.press("=") && d.sample.calculator().entry() == "42");
    // Typing goes to the current window.
    d.desk.type("+1\n"); d.wait(0.5f);
    CHECK(d.sample.calculator().entry() == "43");
    // Too many windows for the taskbar: the buttons shrink but stay.
    for (const start::App& a : d.session.apps()) d.desk.open(a.id);
    d.wait(1);
    float right = 0;
    for (const Element& e : d.desk.elements())
        if (e.area.y >= kHeight - Desktop::kBar) right = std::max(right, e.area.right());
    CHECK(right <= kWidth - 300 && d.desk.windows().size() == d.session.apps().size());
}
void test_menu(Font& f) {
    Desk d(f);
    preview::sample_windows(d.desk);
    d.wait(1);
    CHECK(!d.desk.menu() && d.press("Start") && d.desk.menu());
    CHECK(d.has("Search field") && d.has("Calculator") && d.has("Habits, Android app") && d.has("Phone tile") && d.has("Calculator tile"));
    CHECK(near(d.area("Browser").y, 355, 2) && near(d.area("Calculator").y, 392, 2) && same(d.area("Phone tile"), {324, 268, 193, 178}) && same(d.area("Messages tile"), {527, 268, 193, 178}));
    CHECK(same(d.area("Calendar tile"), {324, 456, 396, 178}) && near(d.area("Photos tile").y, 644) && near(d.area("Calculator tile").y, 738));
    const Surface open = d.shot();
    CHECK(pixel(open, 730, 300) == 0xff000000u && pixel(open, 4, 852) == 0xff6d45e6u);
    // A click outside closes it; so does Start and Escape.
    d.click({1200, 700});
    CHECK(!d.desk.menu());
    CHECK(d.press("Start") && d.press("Start") && !d.desk.menu());
    d.press("Start"); d.desk.back(); d.wait(1);
    CHECK(!d.desk.menu());
    // A tile and a row open an app.
    d.press("Start");
    CHECK(d.press("Clock tile") && !d.desk.menu() && d.desk.focused() == kClock);
    d.press("Start");
    CHECK(d.press("Settings") && d.desk.focused() == kSettings);
    // Typing searches; Enter opens the first thing found.
    d.press("Start");
    d.desk.type("calcu"); d.wait(0.5f);
    CHECK(d.desk.search() == "calcu" && d.has("Calculator") && !d.has("Calendar"));
    d.desk.backspace(); d.desk.type("u"); d.desk.key(start::Key::enter); d.wait(1);
    CHECK(!d.desk.menu() && d.desk.focused() == kCalculator && d.desk.search().empty());
    d.press("Start");
    d.desk.type("lease"); d.wait(0.5f);
    CHECK(d.press("Lease renewal.pdf, in Files") && d.desk.focused() == kFiles && !d.desk.menu());
    d.press("Start");
    d.desk.type("qqqq"); d.desk.type("\n"); d.wait(0.5f);
    CHECK(d.desk.menu()); // nothing to open
    for (int i = 0; i < 200; ++i) d.desk.type("long");
    CHECK(d.desk.search().size() <= 40);
}
void test_motion(Font& f) {
    Desk d(f);
    d.wait(1);
    CHECK(!d.desk.moving());
    d.desk.open(kClock); d.desk.advance(kFrame);
    CHECK(d.desk.moving());
    d.wait(1);
    CHECK(!d.desk.moving());
    d.desk.set_menu(true); d.desk.advance(kFrame);
    const Surface early = d.shot();
    d.wait(1);
    CHECK(differences(early, d.shot()) > 1000);
    d.desk.set_menu(false); d.wait(1);
    d.desk.minimise(kClock); d.desk.advance(kFrame);
    CHECK(d.desk.moving());
    d.wait(1);
    CHECK(!d.desk.moving());
    d.desk.close(kClock); d.wait(1);
    CHECK(d.desk.windows().empty() && !d.desk.moving());
    // With reduce motion everything is simply there, and nothing redraws by itself.
    d.session.device.reduce_motion = true;
    d.desk.open(kCalculator); d.desk.advance(kFrame);
    CHECK(!d.desk.moving() && std::isinf(d.desk.next_frame_in()));
    const Surface at_once = d.shot();
    d.wait(1);
    CHECK(differences(at_once, d.shot()) == 0);
    d.desk.set_menu(true); d.desk.advance(kFrame);
    CHECK(!d.desk.moving() && std::isinf(d.desk.next_frame_in()));
}
void test_text_size(Font& f) {
    Desk d(f);
    d.session.device.reduce_motion = true;
    preview::sample_windows(d.desk);
    d.wait(1);
    const Rect narrow = d.area("Notes, current window");
    const Surface small = d.shot();
    d.session.device.text_scale = 1.3f;
    d.wait(0.2f);
    CHECK(d.area("Notes, current window").w > narrow.w + 5); // the label still fits its button
    CHECK(differences(small, d.shot(), {1150, 848, 290, 52}) > 100); // the status items grow too
}
void test_restart_shell(Font& f) { // a shell can go away without closing apps
    preview::Sample sample;
    start::Session session(preview::sample_apps());
    sample.install(session);
    auto desk = std::make_unique<Desktop>(f, session, kWidth, kHeight);
    desk->open(kNotes);
    for (int i = 0; i < 60; ++i) desk->advance(kFrame);
    desk->type("kept");
    const std::string written = sample.notes().body();
    desk = std::make_unique<Desktop>(f, session, kWidth, kHeight);
    desk->adopt();
    for (int i = 0; i < 60; ++i) desk->advance(kFrame);
    CHECK((desk->windows() == std::vector<int>{kNotes}) && sample.notes().body() == written && written.ends_with("kept"));
}
void test_session(Font& f) {
    Desk d(f);
    preview::sample_windows(d.desk);
    d.wait(1);
    d.session.crash(kNotes); d.wait(1);
    CHECK(d.desk.frame(kNotes).w == 0 && !d.has("Notes, current window"));
    d.session.ask_to_open(kCamera); d.wait(1);
    CHECK(d.desk.focused() == kCamera);
    d.session.uninstall(kFiles); d.wait(1);
    CHECK(d.desk.frame(kFiles).w == 0);
    d.press("Start");
    CHECK(!d.has("Files") && !d.has("Files tile"));
    d.desk.open(999); d.desk.close(999); d.desk.minimise(999); d.desk.maximise(999);
    CHECK(d.desk.frame(999).w == 0);
}
void test_keys(Font& f) {
    Desk d(f);
    d.wait(1);
    d.press("Start");
    const Surface plain = d.shot();
    d.desk.key(start::Key::down);
    CHECK(differences(plain, d.shot()) > 100); // the highlight is drawn
    for (int i = 0; i < 200 && d.desk.menu(); ++i) {
        d.desk.key(start::Key::down);
        if (i == 30) d.desk.key(start::Key::enter);
    }
    d.wait(1);
    CHECK(!d.desk.menu() && d.desk.windows().size() == 1);
}
void test_small_screen(Font& f) {
    Desk d(f, 800, 600);
    preview::sample_windows(d.desk);
    d.wait(1);
    for (const int id : d.desk.windows()) CHECK(d.desk.frame(id).y >= 0 && d.desk.frame(id).x < 800 && d.desk.frame(id).y < 600 - Desktop::kBar);
    d.press("Start");
    CHECK(d.area("Search field").y >= 0 && d.area("Calculator").w > 0);
    CHECK(d.shot().width() == 800);
}
void test_monkey(Font& f, int rounds) {
    preview::Sample sample;
    start::Session session(preview::sample_apps());
    start::Shell phone(f, session, 390, 844);
    preview::sample_layout(phone);
    sample.install(session);
    Desktop desk(f, session, kWidth, kHeight);
    preview::sample_desktop(desk);
    phone.key(start::Key::enter); // unlock
    std::mt19937 random(7);
    auto any = [&](float limit) { return std::uniform_real_distribution<float>(0, limit)(random); };
    auto one = [&](unsigned n) { return static_cast<unsigned>(random() % n); };
    Surface frame;
    const int ids = static_cast<int>(session.apps().size()) + 2;
    for (int i = 0; i < rounds; ++i) {
        const std::vector<Element> all = desk.elements();
        const Vec2 at = !all.empty() && one(2) ? all[one(static_cast<unsigned>(all.size()))].area.centre() : Vec2{any(kWidth + 40) - 20, any(kHeight + 40) - 20};
        switch (one(22)) {
        case 0: case 1: case 2: case 3: case 4: case 5: desk.pointer_down(at); break;
        case 6: case 7: case 8: case 9: desk.pointer_move(at); break;
        case 10: case 11: case 12: case 13: desk.pointer_up(); break;
        case 14: desk.pointer_cancel(); break;
        case 15: desk.type(one(5) ? "a" : "\n"); break;
        case 16: if (one(2)) desk.backspace(); else desk.back(); break;
        case 17: desk.key(static_cast<start::Key>(one(5))); break;
        case 18: desk.open(1 + static_cast<int>(one(static_cast<unsigned>(ids)))); break;
        case 19: if (one(30) == 0) session.crash(1 + static_cast<int>(one(static_cast<unsigned>(ids)))); break;
        case 20: if (one(200) == 0) session.uninstall(1 + static_cast<int>(one(static_cast<unsigned>(ids)))); break;
        case 21: session.device.reduce_motion = one(2) != 0; if (one(20) == 0) desk.adopt(); if (one(20) == 0) phone.advance(kFrame); if (one(40) == 0) phone.lock(); else if (one(4) == 0) phone.key(start::Key::enter); break;
        }
        desk.advance(one(10) ? kFrame : any(0.6f));
        if (i % 37 == 0) desk.draw(frame);
        const std::vector<int> open = desk.windows();
        for (const int id : open) {
            const Rect r = desk.frame(id);
            CHECK(r.w >= 1 && r.h >= 1 && r.x > -kWidth && r.x < kWidth && r.y >= -1 && r.y < kHeight);
        }
        if (failures) break;
    }
}
} // namespace
int main(int argc, char** argv) {
    if (argc < 2) return 2;
    const std::vector<std::uint8_t> bytes = read_bytes(argv[1]);
    const auto font = Font::open(bytes);
    if (!font) return 2;
    test_board(*font);
    test_one_instance(*font);
    test_locked(*font);
    test_sound(*font);
    test_back_to_phone(*font);
    test_windows(*font);
    test_content(*font);
    test_menu(*font);
    test_motion(*font);
    test_text_size(*font);
    test_restart_shell(*font);
    test_session(*font);
    test_keys(*font);
    test_small_screen(*font);
    test_monkey(*font, argc > 2 ? std::atoi(argv[2]) : 3000);
    std::printf("%s  desktop\n", failures ? "FAIL" : "PASS");
    return failures ? 1 : 0;
}
