// The phone's Start screen: tiles, app list, lock screen and the movement
// between them. It draws into memory and is told about touches and time, so it
// runs the same on a PC, in a test and later on PARAMA.
#pragma once
#include <limits>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "parama/start/grid.hpp"
#include "parama/start/wallpaper.hpp"
#include "parama/ui/icon.hpp"
#include "parama/ui/motion.hpp"
#include "parama/ui/text.hpp"
namespace parama::start {
// What an app hands over for its tile. It is plain data with fixed limits: an
// app cannot run code in Start or draw outside its tile.
struct Face {
    std::string title = {}, body = {}, big = {};
    int picture = -1; // a built-in scene, or none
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
};
enum class View { lock, start, list, app };
struct Element { std::string name; ui::Rect area; }; // for tests and screen readers

class Shell {
public:
    Shell(ui::Font& font, std::vector<App> apps, float width, float height);
    ~Shell();
    // Touch or mouse, in layout units.
    void pointer_down(ui::Vec2 at);
    void pointer_move(ui::Vec2 at);
    void pointer_up();
    void pointer_cancel();
    void type(std::string_view text);
    void backspace();
    void back();
    void home();
    void lock(); // the power button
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
    std::vector<Element> elements() const;
private:
    struct Tile;
    enum class Gesture { none, undecided, scroll, page, carry, unlock, ignored };
    const App* app(int id) const;
    ui::Rect home_rect(const Placement& p) const;
    ui::Rect tile_rect(int id) const;
    int tile_at(ui::Vec2 at) const;
    int list_row_at(ui::Vec2 at) const;
    ui::Rect resize_button() const;
    ui::Rect unpin_button() const;
    ui::Rect letter_rect(int letter) const;
    void aim_tiles();
    void tap(ui::Vec2 at);
    void hold();
    void open(int id);
    void enter_start();
    void leave_edit();
    void go_to_page(float page);
    void rebuild_list();
    void carry_to(ui::Vec2 at);
    bool wallpaper_visible() const;
    bool moving() const;
    bool dragged(const ui::Spring& s) const; // a finger holds it where it is
    void draw_tile_face(ui::Canvas& c, const App& a, std::size_t face, Size size, ui::Rect r) const;
    void draw_start(ui::Canvas& c, float scale);
    void draw_list(ui::Canvas& c);
    void draw_app(ui::Canvas& c);
    void draw_lock(ui::Canvas& c);
    void draw_bars(ui::Canvas& c);

    ui::Font& font_;
    std::vector<App> apps_;
    float width_, height_;
    ui::Color accent_ = ui::rgb(0x6D45E6);
    Grid grid_, carry_origin_;
    std::map<int, std::unique_ptr<Tile>> tiles_;
    float now_ = 0, hour_ = 18.4f;
    std::string clock_ = "18:24", date_ = "Wednesday, 23 December";
    bool reduce_motion_ = false, battery_saver_ = false, screen_on_ = true;
    bool page_held_ = false;      // this touch caught a turning page
    float still_time_ = 5;        // where the wallpaper's clock stopped
    ui::Spring unlock_, page_, edit_, jump_;
    ui::Scroller scroll_[2];
    float entrance_ = 1;          // 0..1, tiles turning in
    float opened_ = 0;            // 0..1, an app covering the screen
    bool opening_ = false;
    int open_app_ = -1, selected_ = -1;
    float next_flip_ = 3;
    std::size_t flip_turn_ = 0;
    struct Row { char letter; int app; float y; };
    std::vector<Row> rows_;
    std::string search_;
    // The touch in progress.
    Gesture gesture_ = Gesture::none;
    ui::Vec2 start_{}, at_{}, grab_{};
    float pressed_for_ = 0, speed_x_ = 0, speed_y_ = 0, since_move_ = 0, page_from_ = 0, unlock_from_ = 0;
    int pressed_tile_ = -1;
    int aim_column_ = -1, aim_row_ = -1;
    float aimed_for_ = 0;
    bool returning_ = false;      // gliding back to the top
    Scene scene_ = Scene::hills;
    ui::Surface wallpaper_, old_wallpaper_;
    float wallpaper_time_ = -1, wallpaper_key_ = -1, scene_fade_ = 1;
};
} // namespace parama::start
