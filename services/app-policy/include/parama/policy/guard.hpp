// Slows down guessing the lock PIN. It never holds the PIN itself: the caller
// gives it something that can check one.
#pragma once
#include <functional>
#include <random>
#include <string>
#include <string_view>
namespace parama::policy {
enum class Attempt { right, wrong, too_soon };
class Guard {
public:
    static constexpr int kFree = 5;              // wrong guesses before any delay
    static constexpr double kFirst = 30, kLongest = 24 * 60 * 60;
    explicit Guard(std::function<bool(std::string_view)> check) : check_(std::move(check)) {}
    // now is seconds on a clock that only moves forward.
    Attempt enter(std::string_view pin, double now);
    double wait(double now) const; // seconds until the next guess is looked at
    int failed() const { return failed_; }
private:
    std::function<bool(std::string_view)> check_;
    int failed_ = 0;
    double until_ = 0, latest_ = 0;
};
// The ten digits in a fresh order, so watching the fingers tells less.
std::string keypad(std::mt19937& random);
} // namespace parama::policy
