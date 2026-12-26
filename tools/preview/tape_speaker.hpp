// A speaker that makes no noise: it plays as time is given to it, and can keep
// what it played. For tests and for the recorded tours.
#pragma once
#include <deque>
#include <vector>
#include "parama/apps/services.hpp"
namespace preview {
class TapeSpeaker final : public parama::apps::Speaker {
public:
    bool keep = false;
    std::size_t queued() const override { return waiting_.size() / 2; }
    void queue(std::span<const std::int16_t> samples) override { waiting_.insert(waiting_.end(), samples.begin(), samples.end()); }
    void clear() override { waiting_.clear(); }
    // Lets this much time go by; what has nothing to play is silence on the tape.
    void play(float seconds) {
        owed_ += static_cast<double>(seconds) * kRate;
        for (; owed_ >= 1; owed_ -= 1) {
            std::int16_t frame[2] = {0, 0};
            if (waiting_.size() >= 2) {
                for (std::int16_t& side : frame) { side = waiting_.front(); waiting_.pop_front(); }
                ++heard_;
            }
            if (keep) tape_.insert(tape_.end(), frame, frame + 2);
        }
    }
    std::size_t heard() const { return heard_; } // frames of real sound played
    const std::vector<std::int16_t>& tape() const { return tape_; }
private:
    std::deque<std::int16_t> waiting_;
    std::vector<std::int16_t> tape_;
    std::size_t heard_ = 0;
    double owed_ = 0;
};
} // namespace preview
