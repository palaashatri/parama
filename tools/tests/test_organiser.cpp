// Calendar and Camera, and a photo from the one arriving in Photos.
#include "screen.hpp"
#include <cmath>
#include "parama/apps/apps.hpp"
#include "parama/apps/organiser.hpp"
#include "test_scene.hpp"
using namespace parama;
using namespace parama::apps;
using policy::Permission;
namespace {
void test_dates() {
    CHECK(days_in(2026, 12) == 31 && days_in(2026, 2) == 28 && days_in(2028, 2) == 29 && days_in(2100, 2) == 28 && days_in(2000, 2) == 29);
    CHECK(weekday({2026, 12, 23}) == 2 && weekday({2026, 12, 1}) == 1 && weekday({2000, 1, 1}) == 5 && weekday({2028, 2, 29}) == 1);
}
void test_calendar(ui::Font& f) {
    ui::Device device; // Wednesday, 23 December 2026
    Calendar calendar;
    calendar.attach(f, device);
    int changes = 0;
    calendar.changed = [&] { ++changes; };
    CHECK(calendar.add({2026, 12, 24}, 18 * 60, "Pick up parcel") && calendar.add({2026, 12, 24}, 10 * 60 + 30, "Standup call"));
    CHECK(calendar.add({2026, 12, 2}, 0, "Past") && !calendar.add({2026, 2, 30}, 0, "No such day") && !calendar.add({2026, 13, 1}, 0, "x"));
    CHECK(!calendar.add({2026, 12, 1}, 24 * 60, "Late") && !calendar.add({2026, 12, 1}, 0, "") && changes == 3);
    const auto next = calendar.upcoming({2026, 12, 23}, 5);
    CHECK(next.size() == 2 && next[0].title == "Standup call" && next[1].title == "Pick up parcel");
    Screen s{calendar};
    s.draw();
    CHECK(calendar.chosen() == (Date{2026, 12, 23}) && s.has("23 December, today"));
    CHECK(s.tap("24 December, 2 events") && s.has("Standup call, 10:30"));
    s.named();
    CHECK(s.tap("Next month") && s.has("1 January") && s.tap("Previous month") && s.has("1 December"));
    CHECK(s.tap("Today") && calendar.chosen().day == 23);
    CHECK(s.tap("New event") && s.has("Title field"));
    calendar.type("Dentist");
    calendar.backspace();
    calendar.type("t");
    CHECK(s.tap("Later hour") && s.tap("Later minutes"));
    s.named();
    CHECK(s.tap("Save"));
    CHECK(calendar.events().size() == 4 && changes == 4 && s.has("Dentist, 10:15"));
    CHECK(s.tap("New event") && s.tap("Save") && calendar.events().size() == 4); // needs a title
    CHECK(calendar.back() && calendar.back() == false);
    CHECK(s.tap("Dentist") && s.tap("Keep") && calendar.events().size() == 4);
    CHECK(s.tap("Dentist") && s.tap("Yes, delete") && calendar.events().size() == 3 && changes == 5);
    calendar.show("Past");
    CHECK(calendar.chosen().day == 2 && calendar.contents().size() == 3);
    // The day turns: a calendar left on today follows it.
    calendar.show("Standup call");
    device.day = 24;
    s.draw();
    CHECK(s.tap("Today") && s.has("24 December, today, 2 events"));
    for (std::size_t i = 0; i < Calendar::kMaxEvents + 5; ++i) calendar.add({2026, 12, 25}, 60, std::string(200, 'x'));
    CHECK(calendar.events().size() == Calendar::kMaxEvents && calendar.events().back().title.size() <= Calendar::kMaxTitle);
    for (int i = 0; i < 4000; ++i) calendar.back();
    s.area = {0, 0, 300, 316};
    s.named();
}
void test_camera(ui::Font& f) {
    ui::Device device;
    policy::Policy policy;
    preview::TestScene scene;
    Camera camera(&scene, policy, 7);
    Photos photos;
    camera.attach(f, device);
    photos.attach(f, device);
    std::shared_ptr<const ui::Surface> got;
    camera.save = [&](std::shared_ptr<const ui::Surface> picture) { got = picture; photos.add(std::move(picture)); };
    const std::size_t before = photos.count();
    Screen s{camera};
    s.draw();
    CHECK(!camera.seeing() && !s.has("Take a photo") && s.has("Camera access is off")); // never asked
    policy.set(7, Permission::camera, true);
    s.draw();
    CHECK(camera.seeing() && s.has("Take a photo") && camera.next_change() <= 0.05f);
    s.named();
    const ui::Surface first = s.surface;
    for (int i = 0; i < 30; ++i) camera.advance(0.05f);
    s.draw();
    CHECK(differences(first, s.surface) > 200); // what it sees moves
    CHECK(s.tap("Take a photo") && camera.taken() == 1 && got && photos.count() == before + 1);
    CHECK(policy.last_used(7, Permission::camera) == device.clock);
    policy.set(7, Permission::camera, false); // taken back while it is open
    s.draw();
    CHECK(!camera.seeing() && !s.has("Take a photo"));
    for (int i = 0; i < 40; ++i) camera.advance(0.05f);
    CHECK(std::isinf(camera.next_change()));
    policy.set(7, Permission::camera, true);
    s.draw();
    CHECK(camera.seeing());
    for (int i = 0; i < 60; ++i) camera.advance(0.05f); // no longer on the screen
    CHECK(!camera.seeing());
    s.area = {0, 0, 300, 316};
    s.named();

    Screen album{photos};
    CHECK(album.tap("Photo 1, Today") && photos.viewing() == 0);
    album.draw();
    CHECK(album.tap("Delete") && photos.count() == before);
    // A picture arriving does not move what is being looked at.
    CHECK(album.tap("Photo 2,") && photos.viewing() == 1);
    photos.add(got);
    CHECK(photos.viewing() == 2 && photos.count() == before + 1);
    for (std::size_t i = 0; i < Camera::kMaxTaken + 5; ++i) photos.add(got);
    CHECK(photos.count() == before + Camera::kMaxTaken);
    photos.add(nullptr);
    CHECK(photos.count() == before + Camera::kMaxTaken);

    Camera none(nullptr, policy, 7);
    none.attach(f, device);
    Screen blind{none};
    blind.draw();
    CHECK(!blind.has("Take a photo") && blind.has("No camera"));
}
void test_monkey(ui::Font& f) {
    ui::Device device;
    policy::Policy policy;
    preview::TestScene scene;
    Camera camera(&scene, policy, 3);
    policy.set(3, Permission::camera, true);
    Calendar calendar;
    calendar.add({2026, 12, 24}, 60, "Something");
    poke(f, device, calendar, 2500);
    poke(f, device, camera, 500);
}
} // namespace
int main(int argc, char** argv) {
    const auto bytes = read_bytes(argc > 1 ? argv[1] : "third_party/sofia-sans/SofiaSans.ttf");
    const auto font = ui::Font::open(bytes);
    if (!font) { std::printf("FAIL no font\n"); return 1; }
    test_dates();
    test_calendar(*font);
    test_camera(*font);
    test_monkey(*font);
    if (failures == 0) std::printf("PASS  calendar and camera\n");
    return failures == 0 ? 0 : 1;
}
