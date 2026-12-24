// Calendar and Camera.
#pragma once
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include "parama/apps/services.hpp"
#include "parama/policy/permissions.hpp"
#include "parama/ui/keyboard.hpp"
#include "parama/ui/page.hpp"
namespace parama::apps {
struct Date {
    int year = 2026, month = 1, day = 1;
    friend auto operator<=>(const Date&, const Date&) = default;
};
int days_in(int year, int month);
int weekday(Date date); // 0 is Monday

class Calendar : public ui::Page {
public:
    static constexpr std::size_t kMaxEvents = 500, kMaxTitle = 60;
    static constexpr int kFirstYear = 1970, kLastYear = 2199;
    struct Event { Date date; int minute; std::string title; };
    bool add(Date date, int minute, std::string title);
    const std::vector<Event>& events() const { return events_; } // in order of time
    std::function<void()> changed; // for the tile
    std::vector<Event> upcoming(Date from, std::size_t most) const;
    Date chosen() const { return chosen_; }
    void type(std::string_view text) override;
    void backspace() override;
    bool back() override;
    void crashed() override;
    bool card(ui::Frame& f, ui::Rect area) override;
    ui::Vec2 window_size() const override { return {420, 600}; }
    std::vector<std::string> contents() const override;
    void show(std::string_view name) override;
protected:
    void build(ui::Frame& f, ui::Rect area) override;
private:
    Date today() const;
    void follow(); // start on today
    void turn(int months);
    void month(ui::Frame& f, ui::Rect area);
    void editor(ui::Frame& f, ui::Rect area);
    float agenda(ui::Frame& body, ui::Rect area, float y, const std::vector<Event>& events, bool dated);
    std::vector<Event> events_;
    Date chosen_{}, seen_today_{};
    bool editing_ = false;
    int minute_ = 9 * 60, removing_ = -1;
    std::string title_;
    ui::Keyboard keyboard_;
};

class Camera : public ui::Page {
public:
    static constexpr int kWidth = 390, kHeight = 520;
    static constexpr std::size_t kMaxTaken = 50;
    Camera(Viewfinder* viewfinder, policy::Policy& policy, int app) : viewfinder_(viewfinder), policy_(policy), app_(app) {}
    std::function<void(std::shared_ptr<const ui::Surface>)> save; // where a picture goes
    std::function<void()> open_photos;
    std::size_t taken() const { return taken_; }
    bool seeing() const { return seeing_ > 0; } // the viewfinder is in use
    void tick(float seconds) override;
    float next_change() const override;
    void crashed() override;
    bool card(ui::Frame& f, ui::Rect area) override;
protected:
    void build(ui::Frame& f, ui::Rect area) override;
private:
    bool allowed(); // holds a grant for as long as the user lets it
    void shoot();
    Viewfinder* viewfinder_;
    policy::Policy& policy_;
    int app_;
    std::optional<policy::Grant> grant_;
    ui::Surface view_;
    std::shared_ptr<const ui::Surface> last_;
    std::size_t taken_ = 0;
    float time_ = 0, seeing_ = 0, flash_ = 0;
};
} // namespace parama::apps
