// The settings and basic apps. Each is a page that lays itself out for the area
// it is given, so the phone and a desktop window show the same running app.
// Their data lives in memory: there is no storage service yet.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include "parama/policy/permissions.hpp"
#include "parama/ui/keyboard.hpp"
#include "parama/ui/page.hpp"
namespace parama::apps {
struct Info {
    int id = 0;
    std::string name;
    ui::Icon icon = ui::Icon::files;
    unsigned asks = 0; // a bit for each policy::Permission it may ask for
    bool android = false;
};
constexpr unsigned asks(policy::Permission p) { return 1u << static_cast<unsigned>(p); }
// What Settings may see and do about other apps.
class Directory {
public:
    virtual std::vector<Info> installed() const = 0;
    virtual void stop(int app) = 0;
    virtual void uninstall(int app) = 0;
protected:
    ~Directory() = default;
};

class Settings : public ui::Page {
public:
    Settings(Directory& directory, policy::Policy& policy) : directory_(directory), policy_(policy) {}
    bool back() override;
    std::vector<std::string> contents() const override;
    void show(std::string_view name) override;
    void show_app(int app);
protected:
    void build(ui::Frame& f, ui::Rect area) override;
private:
    enum class Screen { root, wifi, bluetooth, mobile, colour, display, sound, monitor, apps, access, storage };
    void open(Screen s);
    void root(ui::Frame& f, ui::Rect area);
    void access(ui::Frame& f, ui::Rect area);
    float row(ui::Frame& f, ui::Rect area, float y, std::string_view title, std::string_view detail, std::string name, std::function<void()> tap);
    float toggle(ui::Frame& f, ui::Rect area, float y, std::string_view title, std::string_view detail, bool on, std::function<void()> flip);
    Directory& directory_;
    policy::Policy& policy_;
    Screen screen_ = Screen::root, parent_ = Screen::root;
    int app_ = 0;
    bool confirm_ = false;
};

class Files : public ui::Page {
public:
    Files();
    bool back() override;
    ui::Vec2 window_size() const override { return {696, 426}; }
    void type(std::string_view text) override;
    void backspace() override;
    bool card(ui::Frame& f, ui::Rect area) override;
    std::vector<std::string> contents() const override;
    void show(std::string_view name) override;
    void add(std::string name, std::string detail); // a file arriving on the phone
protected:
    void build(ui::Frame& f, ui::Rect area) override;
private:
    struct Node {
        std::string name, detail;
        std::uint64_t bytes = 0;
        int age = 0; // days since it changed
        bool folder = false;
        std::vector<Node> inside;
    };
    Node& place();
    const Node& place() const;
    std::vector<std::size_t> visible() const;
    void open_entry(std::size_t index);
    void phone(ui::Frame& f, ui::Rect area);
    void window(ui::Frame& f, ui::Rect area);
    Node roots_[3];
    int root_ = 0;
    std::vector<std::size_t> path_;
    std::vector<std::string> selected_;
    bool finding_ = false, selecting_ = false, menu_ = false, newest_ = false;
    std::string find_, marked_;
    ui::Keyboard keyboard_;
};

class Notes : public ui::Page {
public:
    static constexpr std::size_t kMaxNotes = 200, kMaxTitle = 80, kMaxBody = 20000;
    Notes(policy::Policy& policy, int app);
    ui::Vec2 window_size() const override { return {636, 386}; }
    void type(std::string_view text) override;
    void backspace() override;
    bool back() override;
    bool card(ui::Frame& f, ui::Rect area) override;
    void crashed() override;
    std::string saved_note() const override;
    std::vector<std::string> contents() const override;
    void show(std::string_view name) override;
    const std::string& title() const;
    const std::string& body() const;
    const std::string& saved_at() const;
    std::size_t count() const { return notes_.size(); }
    bool keyboard_shown() const { return typing_; }
protected:
    void build(ui::Frame& f, ui::Rect area) override;
private:
    struct Note {
        std::string title, body, saved = "22:47";
        std::vector<int> photos;
    };
    enum class Sheet { none, share, remove, more, photos };
    Note& note() { return notes_[current_]; }
    const Note& note() const { return notes_[current_]; }
    void changed();
    void add_note();
    void phone(ui::Frame& f, ui::Rect area);
    void window(ui::Frame& f, ui::Rect area);
    float text_of_note(ui::Frame& f, ui::Rect area, float y, bool wide);
    void sheet(ui::Frame& f, ui::Rect area);
    policy::Policy& policy_;
    int app_;
    std::vector<Note> notes_;
    std::size_t current_ = 0;
    bool listing_ = false, typing_ = true, in_title_ = false;
    Sheet sheet_ = Sheet::none;
    std::string clipboard_, message_;
    float content_ = 300; // how tall the open note was last time
    ui::Keyboard keyboard_;
};

class Clock : public ui::Page {
public:
    Clock();
    bool back() override;
    bool card(ui::Frame& f, ui::Rect area) override;
    void tick(float seconds) override;
    float next_change() const override;
    std::string next_alarm(); // "in 8 hours 12 minutes", or why there is none
    float timer_left() const { return left_; }
    std::size_t alarms() const { return alarms_.size(); }
protected:
    void build(ui::Frame& f, ui::Rect area) override;
private:
    struct Alarm {
        int minute = 0;
        unsigned days = 0; // a bit for each day from Monday; none means once
        std::string label;
        bool on = true;
    };
    void editor(ui::Frame& f, ui::Rect area);
    std::vector<Alarm> alarms_;
    Alarm draft_;
    bool editing_ = false, selecting_ = false, menu_ = false, running_ = false;
    float left_ = 300;
};

class Calculator : public ui::Page {
public:
    void press(std::string_view key); // "0".."9" . C ± % ÷ × − + = ⌫
    ui::Vec2 window_size() const override { return {316, 436}; }
    std::string entry() const;
    std::string expression() const { return line_; }
    void type(std::string_view text) override;
    void backspace() override { press("⌫"); }
    bool card(ui::Frame& f, ui::Rect area) override;
protected:
    void build(ui::Frame& f, ui::Rect area) override;
private:
    double value() const;
    std::string current_ = "0", line_;
    std::vector<double> numbers_;
    std::vector<std::string> operators_;
    bool fresh_ = false, error_ = false;
};

class Photos : public ui::Page {
public:
    Photos();
    std::function<void()> open_camera; // set by whoever can start the camera
    static constexpr std::size_t kMaxTaken = 50;
    void add(std::shared_ptr<const ui::Surface> picture); // one just taken
    bool back() override;
    bool card(ui::Frame& f, ui::Rect area) override;
    void tick(float seconds) override;
    float next_change() const override;
    void type(std::string_view text) override;
    void backspace() override;
    std::size_t count() const { return photos_.size(); }
    int viewing() const { return viewing_; } // -1 in the grid
protected:
    void build(ui::Frame& f, ui::Rect area) override;
private:
    struct Photo {
        int picture = 0;
        std::string group;
        bool favourite = false;
        std::shared_ptr<const ui::Surface> taken = {}; // from the camera, instead of a built-in one
    };
    void draw_photo(ui::Frame& f, ui::Rect area, const Photo& photo) const;
    void grid(ui::Frame& f, ui::Rect area);
    void viewer(ui::Frame& f, ui::Rect area);
    std::vector<Photo> photos_;
    std::vector<int> selected_;
    int viewing_ = -1;
    bool selecting_ = false, finding_ = false, menu_ = false, slideshow_ = false;
    float shown_for_ = 0;
    std::string find_;
    ui::Keyboard keyboard_;
};
} // namespace parama::apps
