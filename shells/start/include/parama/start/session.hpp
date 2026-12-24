// What both shells share: the apps that are installed and running, what they
// have to say, and the phone's settings. The phone and the desktop show the
// same session, so an app is never started twice.
#pragma once
#include <cstdint>
#include <map>
#include <string>
#include <vector>
#include "parama/apps/apps.hpp"
namespace parama::start {
// What an app hands over for its tile. It is plain data with fixed limits: an
// app cannot run code in Start or draw outside its tile.
struct Face {
    std::string title = {}, body = {}, big = {}, corner = {};
    int picture = -1; // one of the built-in photographs, or none
};
enum class Attention { normal, fresh, stopped };
struct App {
    int id = 0;
    std::string name = {};
    ui::Icon icon = ui::Icon::files;
    std::vector<Face> faces = {};
    int count = 0;
    Attention state = Attention::normal;
    bool clear = false;   // shows the wallpaper through the tile
    bool android = false;
    bool quiet = false;   // the count shows on the lock screen, not on the tile
    std::string saved = {}; // for a stopped app: what was kept
};
// Keys that move a highlight and choose, for use without touch.
enum class Key { up, down, left, right, enter };
// Something a search found: an app, or a thing inside one.
struct Found {
    int app = -1;
    std::string thing = {};
};
struct Notice {
    int app = 0;
    std::string title, body, time;
};

class Session final : public apps::Directory {
public:
    static constexpr std::size_t kMaxApps = 200, kMaxNotices = 30;
    explicit Session(std::vector<App> apps);
    ui::Device device;
    policy::Policy policy;

    const std::vector<App>& apps() const { return apps_; } // sorted by name
    const App* app(int id) const;
    // New content for an app's tile. Its name and icon cannot be changed.
    void update(App next);
    std::uint32_t revision(int id) const; // rises with every change to it
    std::uint32_t changes() const { return changes_; } // ... or to any app
    // A program asking for another app to be opened; the shell takes it.
    void ask_to_open(int id) { asked_ = id; }
    int take_request() { const int id = asked_; asked_ = -1; return id; }

    // The program behind an app, if it has one. It must outlive the session.
    void install(int id, ui::Page& page, unsigned asks = 0);
    ui::Page* program(int id);
    void permits(int id, unsigned asks); // what an app may ask the user for
    void attach(ui::Font& font);

    void open(int id);  // brings it to the front of the running apps
    void close(int id); // ends it
    void crash(int id); // it stopped on its own; unsaved work is lost
    const std::vector<int>& running() const { return running_; } // latest first
    int uses(int id) const;
    std::uint64_t opened_at(int id) const; // 0 if never opened

    void notify(Notice notice);
    const std::vector<Notice>& notices() const { return notices_; } // newest first
    void clear_notices();

    void advance(float seconds);
    // Apps whose name begins with what was typed, then those with a later word
    // that does, then things inside apps.
    std::vector<Found> search(std::string_view typed) const;
    bool locked = false; // set by the phone's lock screen; apps cannot reach it
    // Seconds until a program changes something by itself.
    float next_change() const;

    std::vector<apps::Info> installed() const override;
    void stop(int app) override;
    void uninstall(int app) override;
private:
    struct Record {
        ui::Page* page = nullptr;
        unsigned asks = 0;
        int uses = 0;
        std::uint64_t opened = 0;
        std::uint32_t revision = 0;
    };
    App* find(int id);
    std::vector<App> apps_;
    std::map<int, Record> records_;
    std::vector<int> running_;
    std::vector<Notice> notices_;
    ui::Font* font_ = nullptr;
    std::uint64_t opens_ = 0;
    std::uint32_t changes_ = 0;
    int asked_ = -1;
};
} // namespace parama::start
