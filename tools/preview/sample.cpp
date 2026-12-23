#include "sample.hpp"
namespace preview {
using namespace parama::start;
using parama::ui::Icon;
std::vector<App> sample_apps() {
    return {
        {.id = kPhone, .name = "Phone", .icon = Icon::phone, .faces = {{}, {.title = "Dad", .body = "Missed call, 20:52"}}, .count = 1},
        {.id = kMessages, .name = "Messages", .icon = Icon::messages,
         .faces = {{.title = "Meera", .body = "Reached. Train was only ten minutes late!"}, {.title = "Arjun", .body = "Can you send me the photos from Sunday?"}},
         .count = 2, .state = Attention::fresh},
        {.id = kCalendar, .name = "Calendar", .icon = Icon::calendar,
         .faces = {{.title = "Standup call", .body = "Tomorrow, 10:30\nPick up parcel after six", .big = "23"}, {.title = "This week", .body = "Three events left\nSunday is free", .big = "Wed"}}},
        {.id = kFiles, .name = "Files", .icon = Icon::files, .faces = {{}, {.title = "38 GB free", .body = "of 64 GB"}}},
        {.id = kCalculator, .name = "Calculator", .icon = Icon::calculator},
        {.id = kNotes, .name = "Notes", .icon = Icon::notes, .faces = {{.title = "Things to pack", .body = "Charger, both cables\nBlue folder\nGift for Dad"}, {.title = "Films to watch", .body = "Four on the list"}}},
        {.id = kBrowser, .name = "Browser", .icon = Icon::browser},
        {.id = kSettings, .name = "Settings", .icon = Icon::settings},
        {.id = kPhotos, .name = "Photos", .icon = Icon::photos, .faces = {{.picture = 0}, {.picture = 1}, {.picture = 2}, {.picture = 3}}},
        {.id = kClock, .name = "Clock", .icon = Icon::clock, .faces = {{.big = "@clock"}}, .clear = true},
        {.id = kCamera, .name = "Camera", .icon = Icon::camera},
        {.id = kHabits, .name = "Habits", .icon = Icon::habits, .faces = {{.title = "Walk", .body = "Five days in a row"}, {}}, .android = true},
    };
}
void sample_layout(Shell& s) {
    s.pin(kClock, Size::wide);
    s.pin(kPhone, Size::medium);
    s.pin(kMessages, Size::medium);
    s.pin(kFiles, Size::small);
    s.pin(kCalculator, Size::small);
    s.pin(kNotes, Size::medium);
    s.pin(kBrowser, Size::small);
    s.pin(kSettings, Size::small);
    s.pin(kPhotos, Size::wide);
    s.pin(kCalendar, Size::wide);
    s.pin(kHabits, Size::medium);
    s.pin(kCamera, Size::medium);
}
} // namespace preview
