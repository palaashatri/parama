// The phone's shell: Start, the app list, the lock screen, the quick panel, the
// open apps and the movement between them. It draws into memory and is told
// about touches and time, so it runs the same on a PC, in a test and later on
// PARAMA.
#pragma once
#include <limits>
#include <map>
#include <memory>
#include <random>
#include <string>
#include <vector>
#include "parama/policy/guard.hpp"
#include "parama/start/grid.hpp"
#include "parama/start/session.hpp"
#include "parama/start/wallpaper.hpp"
#include "parama/ui/motion.hpp"
namespace parama::start {
enum class View { lock, start, list, app, panel, switcher };
enum class Order { name, recent, use }; // how the app list is sorted
using ui::Element;

class Shell {
public:
    Shell(ui::Font& font, std::vector<App> apps, float width, float height); // its own session
    Shell(ui::Font& font, Session& session, float width, float height);       // one shared with others
    ~Shell();
    Session& session() { return *session_; }
    ui::Device& device() { return session_->device; }
    // Touch or mouse, in layout units.
    void pointer_down(ui::Vec2 at);
    void pointer_move(ui::Vec2 at);
    void pointer_up();
    void pointer_cancel();
    void type(std::string_view text);
    void backspace();
    void back();
    void home();
    void lock();
    // The buttons on the side of a phone.
    void power();          // screen off and locked, or on again
    void volume(int step); // of what is playing, or else of the ringer
    bool screen_on() const { return screen_on_; }
    void key(Key k); // for a keyboard: moves a highlight and activates it
    // Asks for a PIN after the swipe. The guard must outlive the shell.
    void set_guard(policy::Guard* guard, std::uint32_t seed);
    void open_panel();
    void open_switcher();
    void set_time(float hour, std::string clock, std::string date);
    void set_reduce_motion(bool on);
    void set_accent(ui::Color color);
    void set_scene(Scene scene); // fades from the old wallpaper to the new one
    // The wallpaper stands still in battery saver; nothing moves with the screen off.
    void set_battery_saver(bool on);
    void set_screen_on(bool on);
    void update(App app); // new tile content for an app that is already there
    void pin(int app, Size size);
    void advance(float seconds);
    void draw(ui::Surface& target, float scale);
    // Seconds until something changes by itself. 0 means draw again now;
    // infinity means sleep until the next touch.
    float next_frame_in() const;
    View view() const;
    bool editing() const { return edit_.target > 0; }
    const Grid& grid() const { return grid_; }
    const std::string& search() const { return search_; }
    Order order() const { return order_; }
    std::vector<Element> elements() const;
private:
    struct Tile {
        ui::Spring x, y, w, h, tilt_x, tilt_y, press, lift;
        std::size_t face = 0, next_face = 0;
        float flip = 1; // 1 = at rest
        ui::Surface front, back;
        std::string front_key, back_key;
        std::uint32_t seen = 0; // the content shown
        float turned = -10;     // when it last turned
        bool placed = false;
        ui::Rect rect() const { return {x.value, y.value, w.value, h.value}; }
        template <typename F> void each(F f) { for (ui::Spring* s : {&x, &y, &w, &h, &tilt_x, &tilt_y, &press, &lift}) f(*s); }
        bool resting() const {
            for (const ui::Spring* s : {&x, &y, &w, &h, &tilt_x, &tilt_y, &press, &lift}) if (!s->resting()) return false;
            return flip >= 1;
        }
    };
    struct Row {
        int app = -1;      // -1 for a heading
        char letter = 0;   // a letter heading
        std::string title = {}; // a heading in words, or a thing found inside an app
        float y = 0;
    };
    enum class Gesture { none, undecided, scroll, page, carry, unlock, pull, push, forward, back, rise, ignored };
    void start();
    const App* app(int id) const { return session_->app(id); }
    ui::Rect home_rect(const Placement& p) const;
    ui::Rect tile_rect(int id) const;
    float nav() const;          // the height of the strip at the bottom
    bool back_swipes() const;   // a swipe in from a side means Back here
    void volume_screen(ui::Frame& f);
    ui::Rect page_area() const;
    int tile_at(ui::Vec2 at) const;
    int list_row_at(ui::Vec2 at) const;
    ui::Rect row_rect(const Row& r) const;
    ui::Rect resize_button() const;
    ui::Rect unpin_button() const;
    ui::Rect letter_rect(int letter) const;
    ui::Scroller& scroller();
    ui::Page* showing();   // the open app's program, when it has the screen
    void sync();           // takes in what changed in the session
    void aim_tiles();
    void tap(ui::Vec2 at);
    void hold();
    void open(int id);
    void close_app();
    void unlock();
    void enter_start();
    void leave_edit();
    void go_to_page(float page);
    void rebuild_list();
    void carry_to(ui::Vec2 at);
    bool wallpaper_visible() const;
    bool moving() const;
    bool dragged(const ui::Spring& s) const; // a finger holds it where it is
    std::vector<ui::Spot> spots(ui::Canvas* c) ; // everything that can be touched now
    void draw_start(ui::Canvas& c, float scale);
    // every: record all rows, seen or not, for a screen reader or a keyboard.
    void list_screen(ui::Frame& f, bool every = false);
    void panel_screen(ui::Frame& f);
    void switcher_screen(ui::Frame& f);
    void pin_screen(ui::Frame& f);
    void bars(ui::Frame& f);
    void draw_app(ui::Canvas& c, float scale);
    void draw_wallpaper_cache(int w, int h, float scale);
    void attempt_pin();
    bool calm() const;
    void focus_move(int step);
    std::vector<Element> ordered() const; // elements in the order a keyboard visits them
    void draw_lock(ui::Canvas& c);

    ui::Font& font_;
    std::unique_ptr<Session> own_;
    Session* session_;
    float width_, height_;
    Grid grid_, carry_origin_;
    std::map<int, std::unique_ptr<Tile>> tiles_;
    float now_ = 0;
    bool battery_saver_ = false, screen_on_ = true;
    bool page_held_ = false;      // this touch caught a turning page
    float still_time_ = 5;        // where the wallpaper's clock stopped
    ui::Spring unlock_, page_, edit_, jump_, panel_, switcher_;
    ui::Scroller scroll_[4];      // Start, app list, open apps, panel
    float entrance_ = 1;          // 0..1, tiles turning in
    float opened_ = 0;            // 0..1, an app covering the screen
    bool opening_ = false;
    int open_app_ = -1, selected_ = -1;
    float next_flip_ = 3;
    std::size_t flip_turn_ = 0;
    std::vector<Row> rows_;
    std::string search_;
    Order order_ = Order::name;
    bool typing_ = false;         // the keyboard is up under the app list
    ui::Keyboard keyboard_;
    int focus_ = -1;              // the keyboard highlight, or -1
    policy::Guard* guard_ = nullptr;
    std::mt19937 random_{1};
    bool asking_pin_ = false, wrong_pin_ = false;
    std::string pin_, keys_;
    // The touch in progress.
    Gesture gesture_ = Gesture::none;
    int edge_ = 0;                // the touch began at the left (1) or right (-1) side
    float volume_for_ = 0;        // how long the volume stays on screen
    bool volume_media_ = false, buttons_ = true;
    ui::Vec2 start_{}, at_{}, grab_{};
    float pressed_for_ = 0, speed_x_ = 0, speed_y_ = 0, since_move_ = 0, page_from_ = 0, unlock_from_ = 0;
    int pressed_tile_ = -1;
    int aim_column_ = -1, aim_row_ = -1;
    float aimed_for_ = 0;
    bool returning_ = false;      // gliding back to the top
    float last_hour_ = -1;
    int shown_wallpaper_ = -1;
    ui::Surface wallpaper_, old_wallpaper_;
    float wallpaper_time_ = -1, wallpaper_key_ = -1, scene_fade_ = 1;
    ui::Surface app_shot_;
    std::uint32_t seen_ = 0;       // the session changes already taken in
};
} // namespace parama::start
