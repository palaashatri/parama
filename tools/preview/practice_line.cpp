#include "practice_line.hpp"
namespace preview {
bool PracticeLine::dial(std::string_view number) {
    if (call_ != Call::none || number.empty()) return false;
    other_ = number;
    call_ = Call::calling;
    for_ = 0;
    return true;
}
void PracticeLine::answer() {
    if (call_ == Call::ringing) call_ = Call::connected;
}
void PracticeLine::hang_up() { call_ = Call::none; }
bool PracticeLine::send(const Text& text) {
    if (text.number.empty() || text.body.empty() || coming_.size() >= 50) return false;
    std::string body = text.body.substr(0, 40);
    while (!body.empty() && (static_cast<unsigned char>(body.back()) & 0xc0) == 0x80) body.pop_back();
    coming_.push_back({{text.number, "Practice reply to “" + body + "”"}, kReplies});
    return true;
}
std::optional<PracticeLine::Text> PracticeLine::receive() {
    for (std::size_t i = 0; i < coming_.size(); ++i) {
        if (coming_[i].in > 0) continue;
        Text text = std::move(coming_[i].text);
        coming_.erase(coming_.begin() + static_cast<std::ptrdiff_t>(i));
        return text;
    }
    return {};
}
void PracticeLine::advance(float seconds) {
    for (Coming& c : coming_) c.in -= seconds;
    if (call_ == Call::none) return;
    for_ += seconds;
    if (call_ == Call::calling && for_ >= kAnswers) call_ = Call::connected;
    else if (call_ == Call::ringing && for_ >= kGivesUp) call_ = Call::none;
}
void PracticeLine::ring(std::string_view number) {
    if (call_ != Call::none) return;
    other_ = number;
    call_ = Call::ringing;
    for_ = 0;
}
void PracticeLine::deliver(std::string_view number, std::string_view body) {
    if (coming_.size() < 50) coming_.push_back({{std::string(number), std::string(body)}, 0});
}
} // namespace preview
