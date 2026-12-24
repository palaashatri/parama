// The apps, driven the way a finger drives them: by what is on the screen.
#include "check.hpp"
#include <algorithm>
#include <random>
#include "parama/apps/apps.hpp"
using namespace parama;
using namespace parama::apps;
using ui::Element;
using ui::Rect;
using ui::Vec2;
namespace {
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
void test_calculator(ui::Font& f) {
    ui::Device device;
    Calculator c;
    c.attach(f, device);
    Screen s{c};
    for (const char* key : {"1", "1", "5", "0", "×", "2", "4", "8"}) CHECK(s.tap(key));
    CHECK(c.expression() == "1,150 ×" && c.entry() == "248"); // as the design shows it
    s.named();
    CHECK(s.tap("=") && c.entry() == "285,200");
    auto run = [&](std::initializer_list<const char*> keys) { c.press("C"); for (const char* k : keys) c.press(k); return c.entry(); };
    CHECK(run({"2", "+", "3", "×", "4", "="}) == "14"); // times before plus
    CHECK(run({"1", "0", "−", "4", "−", "3", "="}) == "3");
    CHECK(run({"7", "÷", "0", "="}) == "Can't divide by zero");
    CHECK(run({"7", "÷", "0", "=", "5"}) == "5");
    CHECK(run({".", "1", "+", ".", "2", "="}) == "0.3");
    CHECK(run({"5", "0", "%"}) == "0.5");
    CHECK(run({"9", "±"}) == "−9" && run({"9", "±", "±"}) == "9");
    CHECK(run({"1", "2", "3", "⌫"}) == "12" && run({"1", "⌫", "⌫"}) == "0");
    CHECK(run({"8", "+", "−", "3", "="}) == "5"); // a second operator replaces the first
    c.press("C");
    for (int i = 0; i < 100; ++i) c.press("9");
    CHECK(c.entry() == "999,999,999,999,999");
    std::mt19937 random(11);
    const char* keys[] = {"0", "1", "9", ".", "C", "±", "%", "÷", "×", "−", "+", "=", "⌫"};
    for (int i = 0; i < 20000; ++i) { c.press(keys[random() % std::size(keys)]); CHECK(c.entry().size() < 40 && c.expression().size() < 400); if (failures > 5) return; }
}
struct FakeDirectory : Directory {
    std::vector<Info> apps = {{1, "Notes", ui::Icon::notes, asks(policy::Permission::photos) | asks(policy::Permission::internet) | asks(policy::Permission::microphone) | asks(policy::Permission::other_files)},
                              {2, "Camera", ui::Icon::camera, asks(policy::Permission::camera)}};
    std::vector<int> stopped, removed;
    std::vector<Info> installed() const override { return apps; }
    void stop(int app) override { stopped.push_back(app); }
    void uninstall(int app) override { removed.push_back(app); std::erase_if(apps, [app](const Info& a) { return a.id == app; }); }
};
void test_settings(ui::Font& f) {
    ui::Device device;
    policy::Policy policy;
    policy.set(1, policy::Permission::microphone, true);
    policy.set(1, policy::Permission::other_files, false);
    FakeDirectory directory;
    Settings app(directory, policy);
    app.attach(f, device);
    Screen s{app};
    s.named();
    CHECK(s.tap("Wi-Fi"));
    CHECK(s.tap("Wi-Fi, on") && !device.wifi && s.has("Wi-Fi, off"));
    CHECK(app.back() && !app.back()); // back to the list, then out
    CHECK(s.tap("Start and colour") && s.tap("Green") && device.accent.g == 0x7A);
    CHECK(s.tap("Wallpaper behind Start, off") && device.start_wallpaper);
    CHECK(s.tap("Sea") && device.wallpaper == 2);
    CHECK(app.back());
    CHECK(s.tap("Display and text size") && s.tap("Larger text") && device.text_scale > 1.2f);
    CHECK(device.nav_buttons && s.tap("Navigation buttons") && !device.nav_buttons && s.tap("Navigation buttons") && device.nav_buttons);
    CHECK(s.tap("Reduce motion, off") && device.reduce_motion);
    const float before = device.brightness;
    CHECK(before < 0.7f && s.tap("Brightness full") && device.brightness > 0.95f);
    CHECK(app.back());
    s.page.pointer_cancel();
    device.text_scale = 1;
    CHECK(s.tap("Sound") && s.tap("Ringer louder") && device.ringer == 8);
    for (int i = 0; i < 40; ++i) s.tap("Alarms quieter");
    CHECK(device.alarm_volume == 0);
    CHECK(app.back());
    s.swipe({200, 700}, {200, 300});
    CHECK(s.tap("What apps can use"));
    CHECK(s.tap("Notes"));
    s.named();
    CHECK(s.has("Photos, off") && s.has("Internet, off") && s.has("Microphone, on") && s.has("Other apps’ files, off"));
    CHECK(!s.has("Camera")); // only what this app may ask for
    const auto grant = policy.open(1, policy::Permission::microphone, "now");
    s.draw();
    const ui::Surface unused = s.surface;
    CHECK(grant && policy.use(*grant, "Monday, 18:21"));
    s.draw();
    CHECK(differences(unused, s.surface) > 50); // the screen says when it was last used
    CHECK(s.tap("Microphone, on") && policy.state(1, policy::Permission::microphone) == policy::Answer::refused);
    CHECK(grant && !policy.use(*grant, "later")); // it stops straight away
    CHECK(s.tap("Internet, off") && policy.state(1, policy::Permission::internet) == policy::Answer::allowed);
    CHECK(s.tap("Stop Notes") && directory.stopped == std::vector<int>{1});
    CHECK(s.tap("Uninstall") && directory.removed.empty()); // it asks first
    CHECK(s.tap("Keep") && directory.removed.empty());
    CHECK(s.tap("Uninstall") && s.tap("Yes, uninstall") && directory.removed == std::vector<int>{1});
    CHECK(policy.state(1, policy::Permission::internet) == policy::Answer::never_asked);
    CHECK(!s.has("Notes"));
    CHECK(app.back() && !app.back());
    app.show("Bluetooth");
    CHECK(s.has("Bluetooth, off"));
    const auto names = app.contents();
    CHECK(std::ranges::find(names, "Bluetooth") != names.end());
}
void test_files(ui::Font& f) {
    ui::Device device;
    Files app;
    app.attach(f, device);
    Screen s{app};
    s.named();
    CHECK(s.has("Pictures, folder, 1,040 items") && s.has("Documents, folder, 18 items") && s.has("Lease renewal.pdf") && s.has("Voice memo 14.wav"));
    CHECK(s.tap("Documents") && !s.has("Lease renewal.pdf"));
    CHECK(app.back() && s.has("Lease renewal.pdf") && !app.back());
    CHECK(s.tap("New folder") && s.has("New folder, folder, 0 items"));
    CHECK(s.tap("Find"));
    app.type("pdf"); s.wait();
    CHECK(s.has("Lease renewal.pdf") && s.has("Marks sheet.pdf") && !s.has("Documents"));
    CHECK(app.back() && s.has("Documents"));
    CHECK(s.tap("Select") && s.tap("Marks sheet.pdf") && s.tap("Delete") && !s.has("Marks sheet.pdf"));
    CHECK(s.tap("Card") && !s.has("Lease renewal.pdf"));
    CHECK(s.tap("Recent") && s.has("Lease renewal.pdf"));
    CHECK(s.tap("Phone"));
    CHECK(s.tap("More") && s.tap("Newest first"));
    CHECK(s.find("Lease renewal.pdf").y < s.find("Voice memo 14.wav").y);
    const auto names = app.contents();
    CHECK(std::ranges::find(names, "Lease renewal.pdf") != names.end());
    app.show("Voice memo 14.wav");
    CHECK(s.has("Voice memo 14.wav"));
    s.area = kWindowArea; // a window: places on the side, files as icons
    s.named();
    CHECK(s.has("Phone") && s.find("Phone").w < 200 && s.has("Documents"));
    CHECK(std::fabs(s.find("Documents").y - s.find("Downloads").y) < 1);
}
void test_notes(ui::Font& f) {
    ui::Device device;
    policy::Policy policy;
    Notes app(policy, 1);
    app.attach(f, device);
    Screen s{app};
    s.named();
    CHECK(app.title() == "Things to pack" && app.keyboard_shown() && app.saved_at() == "22:47");
    const std::string before = app.body();
    device.clock = "22:51";
    CHECK(s.tap("t") && s.tap("e") && s.tap("a"));
    CHECK(app.body() == before + "tea" && app.saved_at() == "22:51"); // saved as typed
    app.backspace(); app.type("é"); app.backspace(); app.backspace();
    CHECK(app.body() == before + "t");
    app.crashed();
    CHECK(app.body() == before + "t"); // nothing typed is lost
    for (int i = 0; i < 100; ++i) app.type(std::string(1000, 'x'));
    CHECK(app.body().size() <= Notes::kMaxBody);
    CHECK(s.tap("Delete this note") && s.tap("Keep") && app.count() == 4);
    CHECK(s.tap("Delete this note") && s.tap("Yes, delete") && app.count() == 3);
    CHECK(s.has("Films to watch") && !s.has("Share")); // deleting goes back to the list
    CHECK(s.tap("Rent split") && app.title() == "Rent split");
    CHECK(s.tap("List") && s.has("Films to watch") && s.tap("Rent split"));
    CHECK(s.tap("Share") && s.tap("Copy the text"));
    const std::string copied = app.body();
    CHECK(s.tap("More") && s.tap("New note") && app.count() == 4 && app.body().empty());
    CHECK(s.tap("Note text") && s.tap("More") && s.tap("Paste") && app.body() == copied); // where the cursor is
    // A photo gets in only through the picker, and leaves when access is taken away.
    CHECK(s.tap("More") && s.tap("Add a photo") && s.tap("Photo 2"));
    CHECK(policy.may_read(1, 2) && !policy.may_read(1, 3) && s.has("Attached photo"));
    policy.set(1, policy::Permission::photos, false);
    CHECK(!s.has("Attached photo") && s.has("Photo access is off"));
    s.area = kWindowArea;
    s.named();
    CHECK(s.has("Things to pack") || s.has("Films to watch"));
    CHECK(!s.has("Space")); // a monitor comes with a keyboard
    for (int i = 0; i < 300; ++i) s.tap("New note");
    CHECK(app.count() <= Notes::kMaxNotes);
}
void test_clock(ui::Font& f) {
    ui::Device device;
    Clock app;
    app.attach(f, device);
    Screen s{app};
    s.named();
    CHECK(app.next_alarm() == "in 8 hours 12 minutes"); // 22:48 on a Wednesday
    CHECK(s.tap("Alarm 07:00, on") && s.has("Alarm 07:00, off"));
    CHECK(app.next_alarm() == "in 22 hours 42 minutes"); // Thursday 21:30
    CHECK(s.tap("Alarm 21:30, on") && s.tap("Alarm 09:15, on"));
    CHECK(app.next_alarm() == "No alarm is on");
    CHECK(s.tap("New alarm") && s.tap("Later hour") && s.tap("Save") && app.alarms() == 5);
    CHECK(app.next_alarm().starts_with("in "));
    CHECK(s.tap("Timer") && s.tap("Start timer"));
    CHECK(app.next_change() <= 1);
    for (int i = 0; i < 600; ++i) app.tick(0.1f);
    CHECK(std::fabs(app.timer_left() - 240) < 1);
    CHECK(s.tap("Pause timer"));
    CHECK(std::isinf(app.next_change()));
    CHECK(s.tap("Reset timer") && app.timer_left() == 300);
    CHECK(s.tap("World") && s.has("London"));
}
void test_photos(ui::Font& f) {
    ui::Device device;
    Photos app;
    app.attach(f, device);
    Screen s{app};
    s.named();
    CHECK(app.count() == 9 && app.viewing() == -1);
    CHECK(s.tap("Photo 1,") && app.viewing() == 0);
    s.swipe({300, 400}, {60, 400});
    CHECK(app.viewing() == 1);
    CHECK(app.back() && app.viewing() == -1 && !app.back());
    CHECK(s.tap("Select") && s.tap("Photo 2,") && s.tap("Delete") && app.count() == 8);
    CHECK(s.tap("Find"));
    app.type("week");
    CHECK(s.has("Last week") || s.has("Photo"));
    CHECK(!s.has("Photo 1,"));
    CHECK(app.back());
    CHECK(s.tap("More") && s.tap("Slideshow") && app.viewing() >= 0);
    const int first = app.viewing();
    for (int i = 0; i < 40; ++i) app.tick(0.1f);
    CHECK(app.viewing() != first);
    CHECK(app.back() && app.viewing() == -1);
    CHECK(s.tap("Albums") && s.has("Favourites"));
    CHECK(s.tap("Shared"));
}
// Random touches on every app, in both shapes.
void test_monkey(ui::Font& f) {
    ui::Device device;
    policy::Policy policy;
    FakeDirectory directory;
    Settings settings(directory, policy);
    Files files;
    Notes notes(policy, 1);
    Clock clock;
    Calculator calculator;
    Photos photos;
    std::mt19937 random(5);
    for (ui::Page* page : std::initializer_list<ui::Page*>{&settings, &files, &notes, &clock, &calculator, &photos}) {
        page->attach(f, device);
        Screen s{*page};
        for (int i = 0; i < 1500; ++i) {
            if (i % 300 == 0) { s.area = (i / 300) % 2 ? Rect{0, 0, 320, 438} : i % 900 == 0 ? kPhoneArea : kWindowArea; device.text_scale = i % 600 == 0 ? 1.3f : 1.0f; }
            const auto spots = page->elements(s.area);
            const Vec2 at = !spots.empty() && random() % 4 ? spots[random() % spots.size()].area.centre()
                                                          : Vec2{static_cast<float>(random() % 700), static_cast<float>(random() % 844)};
            switch (random() % 8) {
            case 0: page->back(); break;
            case 1: page->type(random() % 2 ? "a" : "7"); break;
            case 2: page->backspace(); break;
            case 3: s.swipe(at, at + Vec2{static_cast<float>(random() % 401) - 200, static_cast<float>(random() % 401) - 200}); break;
            default: page->pointer_down(at, s.area); page->advance(random() % 16 == 0 ? 0.7f : 0.02f); page->pointer_up(); break;
            }
            page->advance(0.1f);
            if (i % 25 == 0) s.draw();
        }
        page->pointer_cancel();
    }
}
} // namespace
int main(int argc, char** argv) {
    const auto bytes = read_bytes(argc > 1 ? argv[1] : "third_party/sofia-sans/SofiaSans.ttf");
    const auto font = ui::Font::open(bytes);
    if (!font) { std::printf("FAIL no font\n"); return 1; }
    test_calculator(*font);
    test_settings(*font);
    test_files(*font);
    test_notes(*font);
    test_clock(*font);
    test_photos(*font);
    test_monkey(*font);
    if (failures == 0) std::printf("PASS  apps\n");
    return failures == 0 ? 0 : 1;
}
