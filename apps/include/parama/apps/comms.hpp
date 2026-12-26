// Phone and Messages. Both work over a Line the machine hands in; without one
// they say so and offer nothing that needs it. Names are shown only while the
// app may read contacts.
#pragma once
#include <functional>
#include <string>
#include <vector>
#include "parama/apps/services.hpp"
#include "parama/policy/permissions.hpp"
#include "parama/ui/keyboard.hpp"
#include "parama/ui/page.hpp"
namespace parama::apps {
class Phone : public ui::Page {
public:
    static constexpr std::size_t kMaxNumber = 20, kMaxLog = 100;
    enum class Kind { out, in, missed };
    Phone(Line* line, const Contacts& contacts, policy::Policy& policy, int app) : line_(line), contacts_(contacts), policy_(policy), app_(app) {}
    std::function<void(const std::string& who)> missed; // for a notice and the tile
    std::function<void()> ring;                         // asks to be brought forward
    std::function<void()> changed;                      // the missed count has changed
    int unseen() const { return unseen_; }              // missed calls not yet looked at
    void record(std::string number, Kind kind, std::string time); // history
    const std::string& dialled() const { return dialled_; }
    std::string caller() const { return who(other_); } // of the call in progress or last made
    std::size_t log() const { return log_.size(); }
    void type(std::string_view text) override;
    void backspace() override;
    bool back() override;
    void tick(float seconds) override;
    float next_change() const override;
    void crashed() override;
    bool card(ui::Frame& f, ui::Rect area) override;
    ui::Vec2 window_size() const override { return {360, 600}; }
    std::vector<std::string> contents() const override;
    void show(std::string_view name) override;
protected:
    void build(ui::Frame& f, ui::Rect area) override;
private:
    struct Entry { std::string number; Kind kind; std::string time; };
    bool may_name() const { return policy_.state(app_, policy::Permission::contacts) == policy::Answer::allowed; }
    std::string who(std::string_view number) const;
    void call(const std::string& number);
    void call_screen(ui::Frame& f, ui::Rect area);
    void dial_pad(ui::Frame& f, ui::Rect area);
    Line* line_;
    const Contacts& contacts_;
    policy::Policy& policy_;
    int app_;
    std::string dialled_, other_;
    std::vector<Entry> log_; // newest first
    Line::Call state_ = Line::Call::none;
    bool answered_ = false, incoming_ = false, declined_ = false;
    float lasted_ = 0;
    int unseen_ = 0;
};

class Messages : public ui::Page {
public:
    static constexpr std::size_t kMaxThreads = 100, kMaxMessages = 500, kMaxText = 500;
    Messages(Line* line, const Contacts& contacts, policy::Policy& policy, int app) : line_(line), contacts_(contacts), policy_(policy), app_(app) {}
    std::function<void(const std::string& who, const std::string& body)> arrived; // for a notice
    std::function<void()> changed; // what is unread has changed: for the tile
    void add(const std::string& number, std::string body, bool mine, std::string time, bool unread = false);
    struct Latest { std::string who, body; };
    std::vector<Latest> latest(std::size_t most) const; // the newest threads
    int unread() const;
    std::size_t threads() const { return threads_.size(); }
    std::size_t messages(std::string_view number) const;
    const std::string& draft() const;
    void type(std::string_view text) override;
    void backspace() override;
    bool back() override;
    void tick(float seconds) override;
    void crashed() override;
    bool card(ui::Frame& f, ui::Rect area) override;
    ui::Vec2 window_size() const override { return {420, 600}; }
    std::vector<std::string> contents() const override;
    void show(std::string_view name) override;
protected:
    void build(ui::Frame& f, ui::Rect area) override;
private:
    struct Message {
        std::string body, time;
        bool mine;
        std::vector<std::string> lines; // the body as wrapped, at the width below
        float wrapped;
    };
    struct Thread {
        std::string number, draft;
        std::vector<Message> messages;
        int unread = 0;
    };
    enum class Screen { list, thread, fresh };
    bool may_name() const { return policy_.state(app_, policy::Permission::contacts) == policy::Answer::allowed; }
    std::string who(std::string_view number) const;
    Thread* find(std::string_view number);
    const Thread* find(std::string_view number) const;
    void open(const std::string& number);
    void send();
    void list(ui::Frame& f, ui::Rect area);
    void conversation(ui::Frame& f, ui::Rect area);
    void fresh(ui::Frame& f, ui::Rect area);
    Line* line_;
    const Contacts& contacts_;
    policy::Policy& policy_;
    int app_;
    std::vector<Thread> threads_; // the one with the newest message first
    std::string open_, number_, note_;
    Screen screen_ = Screen::list;
    bool typing_ = false;
    float unseen_ = 100;
    ui::Keyboard keyboard_;
};
} // namespace parama::apps
