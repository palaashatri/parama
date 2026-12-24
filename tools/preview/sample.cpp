#include "sample.hpp"
#include "media_files.hpp"
#include <cstdio>
namespace preview {
using namespace parama;
using namespace parama::start;
using ui::Icon;
using policy::Permission;
std::vector<App> sample_apps() {
    return {
        {.id = kPhone, .name = "Phone", .icon = Icon::phone, .faces = {{}, {.title = "Dad", .body = "Missed call, 20:52"}}, .count = 1, .quiet = true},
        {.id = kMessages, .name = "Messages", .icon = Icon::messages,
         .faces = {{.title = "Meera", .body = "Reached. Train was only ten minutes late!"}, {.title = "Arjun", .body = "Can you send me the photos from Sunday?"}},
         .count = 2, .state = Attention::fresh},
        {.id = kCalendar, .name = "Calendar", .icon = Icon::calendar,
         .faces = {{.title = "Standup call", .body = "Tomorrow, 10:30\nPick up parcel after six", .big = "23", .corner = "Wed"},
                   {.title = "This week", .body = "Three events left\nSunday is free", .big = "23", .corner = "Wed"}}},
        {.id = kFiles, .name = "Files", .icon = Icon::files},
        {.id = kCalculator, .name = "Calculator", .icon = Icon::calculator},
        {.id = kNotes, .name = "Notes", .icon = Icon::notes,
         .faces = {{.body = "Things to pack\nCharger, both cables\nBlue folder\nGift for Dad"}, {.body = "Films to watch\nFour on the list"}}},
        {.id = kBrowser, .name = "Browser", .icon = Icon::browser},
        {.id = kSettings, .name = "Settings", .icon = Icon::settings},
        {.id = kPhotos, .name = "Photos", .icon = Icon::photos, .faces = {{.picture = 0}, {.picture = 3}, {.picture = 4}, {.picture = 5}}},
        {.id = kClock, .name = "Clock", .icon = Icon::clock, .faces = {{.big = "@clock"}}, .clear = true},
        {.id = kCamera, .name = "Camera", .icon = Icon::camera},
        {.id = kMusic, .name = "Music", .icon = Icon::music},
        {.id = kVideos, .name = "Videos", .icon = Icon::video},
        {.id = kHabits, .name = "Habits", .icon = Icon::habits, .faces = {{.title = "Walk", .body = "Five days in a row"}, {}}, .android = true},
    };
}
void Sample::install(Session& session, apps::Speaker* speaker) {
    using apps::asks;
    contacts_ = {{"Meera", "555-0101"}, {"Arjun", "555-0102"}, {"Dad", "555-0103"}};
    phone_ = std::make_unique<apps::Phone>(&line_, contacts_, session.policy, kPhone);
    messages_ = std::make_unique<apps::Messages>(&line_, contacts_, session.policy, kMessages);
    calendar_ = std::make_unique<apps::Calendar>();
    camera_ = std::make_unique<apps::Camera>(&scene_, session.policy, kCamera);
    music_ = std::make_unique<apps::Music>(speaker);
    videos_ = std::make_unique<apps::Videos>();
    settings_ = std::make_unique<apps::Settings>(session, session.policy);
    files_ = std::make_unique<apps::Files>();
    notes_ = std::make_unique<apps::Notes>(session.policy, kNotes);
    clock_ = std::make_unique<apps::Clock>();
    calculator_ = std::make_unique<apps::Calculator>();
    photos_ = std::make_unique<apps::Photos>();
    photos_->open_camera = [&session] { session.ask_to_open(kCamera); };
    session.install(kSettings, *settings_);
    session.install(kFiles, *files_);
    session.install(kNotes, *notes_, asks(Permission::photos) | asks(Permission::internet) | asks(Permission::microphone) | asks(Permission::other_files));
    session.install(kClock, *clock_);
    session.install(kCalculator, *calculator_);
    session.install(kPhotos, *photos_);
    session.install(kPhone, *phone_, asks(Permission::contacts) | asks(Permission::microphone));
    session.install(kMessages, *messages_, asks(Permission::contacts) | asks(Permission::internet));
    session.install(kCalendar, *calendar_);
    session.install(kCamera, *camera_, asks(Permission::camera) | asks(Permission::microphone));
    session.install(kMusic, *music_);
    session.install(kVideos, *videos_);
    session.policy.set(kNotes, Permission::photos, true);
    session.policy.set(kNotes, Permission::microphone, true);
    session.policy.open(kNotes, Permission::microphone, "Monday, 18:20");
    session.policy.set(kNotes, Permission::other_files, false);
    session.policy.set(kCamera, Permission::camera, true);
    session.policy.set(kPhone, Permission::contacts, true);
    session.policy.set(kMessages, Permission::contacts, true);
    for (const char* key : {"1", "1", "5", "0", "×", "2", "4", "8"}) calculator_->press(key);
    messages_->add("555-0103", "Dinner at eight on Sunday?", false, "Mon");
    messages_->add("555-0103", "Yes. I will bring the sweets.", true, "Mon");
    messages_->add("555-0102", "Can you send me the photos from Sunday?", false, "21:15", true);
    messages_->add("555-0101", "Leaving now, see you on the other side.", false, "19:55");
    messages_->add("555-0101", "Safe travels!", true, "19:58");
    messages_->add("555-0101", "Reached. Train was only ten minutes late!", false, "22:41", true);
    phone_->record("555-0102", apps::Phone::Kind::out, "18:05");
    phone_->record("555-0103", apps::Phone::Kind::missed, "20:52");
    calendar_->add({2026, 12, 24}, 10 * 60 + 30, "Standup call");
    calendar_->add({2026, 12, 24}, 18 * 60 + 15, "Pick up parcel");
    calendar_->add({2026, 12, 27}, 11 * 60, "Lunch with Meera");
    const char* tunes[] = {"Morning scales", "Rain on tin", "Night bus"};
    for (int i = 0; i < 3; ++i) music_->add(tunes[i], "Made for this preview", tune(i));
    videos_->add("Sunrise", y4m(160, 120, 10, 60, 0));
    videos_->add("Waves", y4m(160, 120, 10, 40, 1));
    connect(session);
    session.notify({kFiles, "Backup finished", "1,204 files copied to the memory card", "19:30"});
    session.notify({kPhone, "Missed call", "Dad", "20:52"});
    session.notify({kMessages, "Arjun", "Can you send me the photos from Sunday?", "21:15"});
    session.notify({kMessages, "Meera", "Reached. Train was only ten minutes late!", "22:41"});
}
// What the apps tell the rest of the phone. They are connected after the sample
// content is in, so the tiles begin as drawn on the design boards.
void Sample::connect(Session& session) {
    camera_->save = [this](std::shared_ptr<const ui::Surface> picture) { photos_->add(std::move(picture)); };
    camera_->open_photos = [&session] { session.ask_to_open(kPhotos); };
    messages_->changed = [this, &session] {
        const App* old = session.app(kMessages);
        if (!old) return;
        App next = *old;
        next.count = messages_->unread();
        if (next.state != Attention::stopped) next.state = next.count > 0 ? Attention::fresh : Attention::normal;
        next.faces.clear();
        for (const auto& latest : messages_->latest(2)) next.faces.push_back({.title = latest.who, .body = latest.body});
        session.update(std::move(next));
    };
    messages_->arrived = [&session](const std::string& who, const std::string& body) {
        session.notify({kMessages, who, body, session.device.clock});
    };
    phone_->changed = [this, &session] {
        const App* old = session.app(kPhone);
        if (!old) return;
        App next = *old;
        next.count = phone_->unseen();
        if (next.count == 0) next.faces = {{}};
        session.update(std::move(next));
    };
    phone_->missed = [&session](const std::string& who) {
        session.notify({kPhone, "Missed call", who, session.device.clock});
        const App* old = session.app(kPhone);
        if (!old) return;
        App next = *old;
        next.faces = {{}, {.title = who, .body = "Missed call, " + session.device.clock}};
        session.update(std::move(next));
    };
    phone_->ring = [this, &session] {
        session.notify({kPhone, "Incoming call", phone_->caller(), session.device.clock});
        session.ask_to_open(kPhone); // the lock screen does not give way to it
    };
    calendar_->changed = [this, &session] {
        const App* old = session.app(kCalendar);
        if (!old) return;
        const ui::Device& d = session.device;
        const auto next_events = calendar_->upcoming({d.year, d.month, d.day}, 2);
        const char* days[] = {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};
        App next = *old;
        Face face{.big = std::to_string(d.day), .corner = days[apps::weekday({d.year, d.month, d.day})]};
        if (next_events.empty()) face.body = "Nothing coming up";
        else face.title = next_events[0].title;
        for (const auto& e : next_events) {
            char when[16];
            std::snprintf(when, sizeof when, "%d.%d, %02d:%02d", e.date.day, e.date.month, e.minute / 60, e.minute % 60);
            if (!face.body.empty()) face.body += '\n';
            face.body += &e == &next_events[0] ? std::string(when) : e.title;
        }
        next.faces = {face};
        session.update(std::move(next));
    };
}
void sample_layout(Shell& s) {
    s.pin(kPhone, Size::medium);
    s.pin(kMessages, Size::medium);
    s.pin(kCalendar, Size::wide);
    s.pin(kFiles, Size::small);
    s.pin(kCalculator, Size::small);
    s.pin(kNotes, Size::medium);
    s.pin(kBrowser, Size::small);
    s.pin(kSettings, Size::small);
    s.pin(kPhotos, Size::wide);
}
void sample_desktop(parama::desktop::Desktop& d) {
    d.pin(kPhone, Size::medium);
    d.pin(kMessages, Size::medium);
    d.pin(kCalendar, Size::wide);
    for (const int id : {kPhotos, kBrowser, kSettings, kCamera, kFiles, kNotes, kClock, kCalculator}) d.pin(id, Size::small);
}
void sample_windows(parama::desktop::Desktop& d) {
    d.open(kFiles, {70, 60, 700, 470});
    d.open(kNotes, {400, 372, 640, 430});
    d.open(kCalculator, {1080, 80, 320, 480});
    d.open(kNotes);
}
} // namespace preview
