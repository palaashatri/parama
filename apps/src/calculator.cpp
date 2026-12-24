#include <cmath>
#include <cstdio>
#include "parama/apps/apps.hpp"
namespace parama::apps {
using namespace ui;
namespace {
constexpr std::size_t kMaxDigits = 15, kMaxTerms = 24;
constexpr const char* kNoDivide = "Can't divide by zero";
std::string plain(double v) {
    char text[64];
    if (std::fabs(v) >= 1e16 || (v != 0 && std::fabs(v) < 1e-9)) std::snprintf(text, sizeof text, "%.9g", v);
    else {
        std::snprintf(text, sizeof text, "%.15g", v);
        if (std::string_view(text).find('e') != std::string_view::npos) std::snprintf(text, sizeof text, "%.9f", v);
    }
    std::string s = text;
    if (s == "-0") s = "0";
    return s;
}
// Commas every three digits, and a real minus sign.
std::string shown(const std::string& s) {
    if (s.find('e') != std::string::npos) return s;
    const std::size_t start = s.starts_with('-') ? 1 : 0, dot = std::min(s.find('.'), s.size());
    std::string out = start ? "−" : "";
    for (std::size_t i = start; i < dot; ++i) {
        if (i > start && (dot - i) % 3 == 0) out += ',';
        out += s[i];
    }
    return out + s.substr(dot);
}
bool times(const std::string& op) { return op == "×" || op == "÷"; }
// Times and divide first, then plus and minus, both from the left.
double total(std::vector<double> numbers, std::vector<std::string> ops) {
    for (std::size_t i = 0; i < ops.size();) {
        if (!times(ops[i])) { ++i; continue; }
        numbers[i] = ops[i] == "×" ? numbers[i] * numbers[i + 1] : numbers[i + 1] == 0 ? NAN : numbers[i] / numbers[i + 1];
        numbers.erase(numbers.begin() + static_cast<std::ptrdiff_t>(i) + 1);
        ops.erase(ops.begin() + static_cast<std::ptrdiff_t>(i));
    }
    double sum = numbers.front();
    for (std::size_t i = 0; i < ops.size(); ++i) sum = ops[i] == "+" ? sum + numbers[i + 1] : sum - numbers[i + 1];
    return sum;
}
} // namespace
double Calculator::value() const { return std::strtod(current_.c_str(), nullptr); }
std::string Calculator::entry() const { return error_ ? kNoDivide : shown(current_); }
void Calculator::press(std::string_view key) {
    const bool digit = key.size() == 1 && key[0] >= '0' && key[0] <= '9';
    if (error_ || key == "C") {
        error_ = false;
        current_ = "0";
        line_.clear();
        numbers_.clear();
        operators_.clear();
        fresh_ = false;
        if (!digit && key != ".") return;
    }
    if (digit) {
        if (fresh_ || current_ == "0") current_ = key;
        else if (current_ == "-0") current_ = "-" + std::string(key);
        else if (std::ranges::count_if(current_, [](char c) { return c >= '0' && c <= '9'; }) < static_cast<std::ptrdiff_t>(kMaxDigits) && current_.size() < 24) current_ += key;
        fresh_ = false;
    } else if (key == ".") {
        if (fresh_) current_ = "0.";
        else if (current_.find_first_of(".e") == std::string::npos) current_ += '.';
        fresh_ = false;
    } else if (key == "⌫") {
        if (fresh_) return;
        current_.pop_back();
        if (current_.empty() || current_ == "-") current_ = "0";
    } else if (key == "±") {
        if (current_ != "0") current_ = current_.starts_with('-') ? current_.substr(1) : "-" + current_;
    } else if (key == "%") {
        current_ = plain(value() / 100);
        fresh_ = true;
    } else if (key == "+" || key == "−" || key == "×" || key == "÷") {
        if (fresh_ && !operators_.empty()) operators_.back() = key;
        else {
            if (operators_.size() >= kMaxTerms) return;
            numbers_.push_back(value());
            operators_.emplace_back(key);
        }
        line_.clear();
        for (std::size_t i = 0; i < numbers_.size(); ++i) line_ += (i ? " " : "") + shown(plain(numbers_[i])) + " " + operators_[i];
        fresh_ = true;
    } else if (key == "=") {
        if (operators_.empty()) { fresh_ = true; return; }
        std::vector<double> numbers = numbers_;
        numbers.push_back(value());
        const double result = total(std::move(numbers), operators_);
        line_ += " " + shown(current_) + " =";
        numbers_.clear();
        operators_.clear();
        fresh_ = true;
        if (!std::isfinite(result)) { error_ = true; line_.clear(); current_ = "0"; return; }
        current_ = plain(std::fabs(result) < 1e16 && result != 0 ? std::strtod(plain(result).c_str(), nullptr) : result);
    }
}
void Calculator::type(std::string_view text) {
    for (const char c : text) {
        if ((c >= '0' && c <= '9') || c == '.' || c == '+' || c == '%' || c == '=') press(std::string_view(&c, 1));
        else if (c == '-') press("−");
        else if (c == '*' || c == 'x') press("×");
        else if (c == '/') press("÷");
        else if (c == '\n') press("=");
        else if (c == 'c' || c == 'C') press("C");
    }
}
void Calculator::build(Frame& f, Rect area) {
    const bool phone = area.h >= 700;
    const Color white = rgb(0xffffff), grey = rgb(0xa9a9b2), dark = rgb(0x1C1C21), mid = rgb(0x2A2A31), accent = f.device().accent;
    const float key_h = phone ? 92 : 50, gap_y = phone ? 4 : 3, side = phone ? 4 : 3;
    const float pad_top = area.bottom() - side - 5 * key_h - 4 * gap_y - (phone ? 0 : 0);
    if (phone) f.text("Calculator", area.x + 20, area.y + 22, {16, Weight::semibold, white});
    const float right = area.right() - (phone ? 20 : 17);
    const TextStyle small{phone ? 24.0f : 17.0f, Weight::regular, grey}, big{phone ? 76.0f : 50.0f, Weight::thin, white, phone ? -2.0f : -1.0f};
    f.text_right(line_, right, pad_top - (phone ? 106 : 72), small);
    // Long answers shrink to fit instead of running off the screen.
    TextStyle fit = big;
    const std::string now = entry();
    const float room = area.w - 40, wide = f.width(now, fit);
    if (wide > room) fit.size *= room / wide;
    f.text_right(now, right, pad_top - (phone ? 37 : 15), fit);
    const char* keys[5][4] = {{"C", "±", "%", "÷"}, {"7", "8", "9", "×"}, {"4", "5", "6", "−"}, {"1", "2", "3", "+"}, {"0", ".", "⌫", "="}};
    const float key_w = (area.w - 2 * side - 3 * 4) / 4;
    for (int row = 0; row < 5; ++row) {
        for (int column = 0; column < 4; ++column) {
            const std::string key = keys[row][column];
            const Rect r{area.x + side + static_cast<float>(column) * (key_w + 4), pad_top + static_cast<float>(row) * (key_h + gap_y), key_w, key_h};
            Color fill = dark, ink = white;
            if (row == 0 || key == "⌫") fill = mid;
            if (column == 3) fill = accent;
            if (key == "=") { fill = white; ink = rgb(0x000000); }
            f.fill(r, fill);
            if (key == "⌫") { const float size = phone ? 40 : 28; f.icon(Icon::erase, {r.centre().x - size / 2, r.centre().y - size / 2, size, size}, ink); }
            else f.text_centre(key, r.centre().x, r.centre().y + 9.6f, {32, Weight::light, ink});
            f.spot(key, r, [this, key] { press(key); });
        }
    }
}
bool Calculator::card(Frame& f, Rect area) {
    f.fill(area, rgb(0x1C1C21));
    f.text_right(line_, area.right() - 16, area.y + 40, {17, Weight::regular, rgb(0xa9a9b2)});
    f.text_right(entry(), area.right() - 16, area.y + 100, {54, Weight::thin, rgb(0xffffff), -1});
    return true;
}
} // namespace parama::apps
