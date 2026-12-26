// The desktop shell: windows, a taskbar and a Start menu, for a monitor. It
// shows the same session as the phone's shell, so an app that is running keeps
// running: its one page is laid out for a window instead of the phone.
#pragma once
#include <memory>
#include <string>
#include <vector>
#include "parama/start/grid.hpp"
#include "parama/start/session.hpp"
#include "parama/ui/motion.hpp"
namespace parama::desktop {
class Desktop {
public:
    static constexpr float kBar = 52, kTitle = 40, kEdge = 2;
    static constexpr float kMinWidth = 300, kMinHeight = 360;
    Desktop(ui::Font& font, start::Session& session, float width, float height);
    ~Desktop();
    Desktop(const Desktop&) = delete;
    Desktop& operator=(const Desktop&) = delete;

    void pointer_down(ui::Vec2 at);
    void pointer_move(ui::Vec2 at);
    void pointer_up();
    void pointer_cancel();
    void type(std::string_view text);
    void backspace();
    void back(); // Escape
    void key(start::Key k);

    void advance(float seconds);
    void draw(ui::Surface& target, float scale = 1);
    bool moving() const;
    float next_frame_in() const;
    std::vector<ui::Element> elements() const; // for tests and screen readers

    // ---- windows
    void open(int app);                 // or brings its window to the front
    void open(int app, ui::Rect frame); // ... at a given place
    void adopt();                       // a window for each app already running
    void close(int app);
    void minimise(int app);
    void maximise(int app); // or puts it back
    std::vector<int> windows() const; // back to front
    int focused() const;              // -1 if none
    ui::Rect frame(int app) const;    // empty if it has no window
    bool minimised(int app) const;
    bool maximised(int app) const;

    // ---- the Start menu
    bool menu() const { return menu_.target > 0.5f; }
    void set_menu(bool open);
    const std::string& search() const { return search_; }
    void pin(int app, start::Size size);

private:
    struct Window;
    enum class Gesture { none, press, move, resize, content, scroll, ignored };
    Window* find(int app);
    const Window* find(int app) const;
    const Window* top() const;
    void sync();
    void focus(int app);
    void remove(int app, bool animate);
    ui::Rect place(const Window& w) const;
    ui::Rect menu_area() const;
    ui::Rect task_area(std::size_t index) const;
    float right_side(ui::Canvas* canvas) const; // draws the status items; returns where they begin
    void clamp(ui::Rect& r) const;
    void menu_screen(ui::Frame& f);
    void taskbar(ui::Frame& f);
    void chrome(ui::Frame& f, Window& w, bool current);
    void draw_window(ui::Canvas& c, ui::Font& font, Window& w, bool current);
    void press_spots(std::vector<ui::Spot>& spots, ui::Vec2 at);
    std::vector<ui::Element> ordered() const;

    ui::Font& font_;
    start::Session& session_;
    float width_, height_;
    std::vector<std::unique_ptr<Window>> windows_; // back to front
    std::vector<int> taskbar_;                     // in the order opened
    start::Grid grid_;
    ui::Spring menu_;
    ui::Scroller list_;
    std::string search_;
    ui::Surface wallpaper_;
    int wallpaper_key_ = -1;
    Gesture gesture_ = Gesture::none;
    int held_ = -1; // the window a gesture is about
    ui::Vec2 start_{}, at_{};
    ui::Rect from_{};
    float now_ = 0, last_title_ = -1, turned_ = 0;
    int last_title_app_ = -1, cascade_ = 0, focus_ = -1;
    std::size_t turn_ = 0;
    std::vector<std::pair<int, std::size_t>> faces_; // which side each tile shows
    std::uint32_t seen_ = 0;
};
} // namespace parama::desktop
