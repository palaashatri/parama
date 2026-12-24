#include "parama/policy/guard.hpp"
#include <algorithm>
namespace parama::policy {
namespace {
bool looks_like_pin(std::string_view pin) {
    return pin.size() >= 4 && pin.size() <= 16 && std::ranges::all_of(pin, [](char c) { return c >= '0' && c <= '9'; });
}
}
double Guard::wait(double now) const { return std::max(0.0, until_ - std::max(now, latest_)); }
Attempt Guard::enter(std::string_view pin, double now) {
    if (wait(now) > 0) return Attempt::too_soon;
    latest_ = std::max(latest_, now);
    if (!looks_like_pin(pin)) return Attempt::wrong;
    if (check_(pin)) {
        failed_ = 0;
        until_ = 0;
        return Attempt::right;
    }
    if (failed_ < 1000) ++failed_;
    if (failed_ >= kFree) {
        double delay = kFirst;
        for (int i = kFree; i < failed_ && delay < kLongest; ++i) delay *= 2;
        until_ = latest_ + std::min(delay, kLongest);
    }
    return Attempt::wrong;
}
std::string keypad(std::mt19937& random) {
    std::string digits = "0123456789";
    std::shuffle(digits.begin(), digits.end(), random);
    return digits;
}
} // namespace parama::policy
