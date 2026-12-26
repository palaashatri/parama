// A screen an app draws: headings to turn between, a body that scrolls and
// things to touch. A shell gives it an area; it lays itself out to fit, so the
// same object serves a phone and a window on a monitor.
#pragma once
#include <initializer_list>
#include <limits>
#include "parama/ui/frame.hpp"
#include "parama/ui/motion.hpp"
namespace parama::ui {
class Page {
public:
    Page();
    virtual ~Page() = default;
    Page(const Page&) = delete;
    Page& operator=(const Page&) = delete;
    // Both outlive the page. Needed before anything else.
    void attach(Font& font, Device& device);
    void draw(Canvas& canvas, Rect area);
    std::vector<Element> elements(Rect area);
    void pointer_down(Vec2 at, Rect area);
    void pointer_move(Vec2 at);
    void pointer_up();
    void pointer_cancel();
    void advance(float seconds);
    bool moving() const;
    int page() const { return current_; }
    void show_page(int page);
    virtual void type(std::string_view) {}
    virtual void backspace() {}
    virtual bool back() { return false; }  // true if the app had somewhere to go back to
    // A summary for the list of open apps. False if the app has nothing to show.
    virtual bool card(Frame&, Rect) { return false; }
    virtual void crashed() {}              // forget what was not saved
    virtual std::string saved_note() const { return {}; } // what a crash would keep
    // How large a window this app would like on a monitor, without its frame.
    virtual Vec2 window_size() const { return {390, 600}; }
    virtual void tick(float) {}            // time passing, even while not shown
    // Seconds until what is shown changes by itself.
    virtual float next_change() const { return std::numeric_limits<float>::infinity(); }
    // Things the app holds that a search should find, and showing one of them.
    virtual std::vector<std::string> contents() const { return {}; }
    virtual void show(std::string_view) {}
protected:
    virtual void build(Frame& frame, Rect area) = 0;
    // The heading: the app's name, then large titles; the current one leads.
    void header(Frame& f, Rect area, std::string_view app, std::initializer_list<std::string_view> pages);
    // name is what a screen reader says, where the label alone is too short.
    struct Command { Icon icon; std::string_view label; std::function<void()> run; std::string_view name = {}; };
    static constexpr float kCommands = 62;
    void commands(Frame& f, Rect area, std::initializer_list<Command> all); // bar along the bottom
    // A frame for a list in this view, moved by how far it has been scrolled.
    Frame scrolled(Frame& f, Rect view, float content_height);
    void scroll_to_top();
    void scroll_to_end(); // at the next layout, as far down as the list goes
    // Called during build by a screen that is swiped through sideways.
    void on_swipe(std::function<void(int)> swipe) { swipe_ = std::move(swipe); }
    Font& font() { return *font_; }
    Device& device() { return *device_; }
private:
    static constexpr int kPages = 4;
    std::vector<Spot> layout(Canvas* canvas, Rect area);
    Font* font_ = nullptr;
    Device* device_ = nullptr;
    Rect area_{};
    Scroller scroll_[kPages];
    Spring turn_;              // how far the headings still have to slide
    std::function<void(int)> swipe_;
    int current_ = 0, count_ = 1;
    enum class Gesture { none, undecided, scroll, turn, held } gesture_ = Gesture::none;
    Vec2 start_{}, at_{};
    float pressed_ = 0, speed_x_ = 0, speed_y_ = 0, since_ = 0;
    bool to_end_ = false;
};
} // namespace parama::ui
