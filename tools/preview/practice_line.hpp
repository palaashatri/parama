// A pretend telephone line for trying Phone and Messages on a PC. Nothing
// leaves the machine: it answers its own calls and replies to its own texts.
#pragma once
#include <deque>
#include <string>
#include "parama/apps/services.hpp"
namespace preview {
class PracticeLine final : public parama::apps::Line {
public:
    static constexpr float kAnswers = 2, kReplies = 3, kGivesUp = 20;
    std::string_view warning() const override { return "Practice line: calls, including emergency calls, reach no one."; }
    bool dial(std::string_view number) override;
    void answer() override;
    void hang_up() override;
    Call call() const override { return call_; }
    std::string_view other() const override { return other_; }
    bool send(const Text& text) override;
    std::optional<Text> receive() override;
    void advance(float seconds);
    void ring(std::string_view number);                      // somebody calls
    void deliver(std::string_view number, std::string_view body); // somebody texts
private:
    struct Coming { Text text; float in; };
    std::deque<Coming> coming_;
    std::string other_;
    Call call_ = Call::none;
    float for_ = 0;
};
} // namespace preview
