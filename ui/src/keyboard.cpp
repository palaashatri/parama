#include "parama/ui/keyboard.hpp"
namespace parama::ui {
void Keyboard::build(Frame& f, Rect area, const std::function<void(std::string_view)>& type, const std::function<void()>& erase) {
    constexpr Color kKey = rgb(0x3A3A42), kWhite = rgb(0xffffff);
    f.fill(area, rgb(0x1C1C21));
    f.spot("Keyboard", area); // touches between keys go nowhere
    constexpr float gap = 4;
    auto key = [&](Rect r, std::string_view label, std::string name, float size, Color color, std::function<void()> run) {
        f.fill(r, color);
        if (!label.empty()) f.text_centre(label, r.centre().x, r.centre().y + size * 0.3f, {size, Weight::regular, kWhite});
        f.spot(std::move(name), {r.x - gap / 2, r.y - 3, r.w + gap, r.h + 6}, std::move(run));
    };
    const std::string_view rows[3] = {symbols_ ? "1234567890" : "qwertyuiop", symbols_ ? "@#&*-+()/" : "asdfghjkl", symbols_ ? "!\"':;?=" : "zxcvbnm"};
    // Where each row of letters begins and how much room it has.
    const float starts[3] = {4, 25, 61}, ends[3] = {4, 25, 60};
    for (std::size_t row = 0; row < 3; ++row) {
        const float unit = (area.w - starts[row] - ends[row] + gap) / static_cast<float>(rows[row].size());
        float x = area.x + starts[row];
        const float y = area.y + 6 + 52 * static_cast<float>(row);
        for (char c : rows[row]) {
            if (shift_ && c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
            const std::string label(1, c);
            key({x, y, unit - gap, 46}, label, label, 21, kKey, [this, type, label] { type(label); shift_ = false; });
            x += unit;
        }
    }
    const float third = area.y + 110, bottom = area.y + 162;
    const Rect shift{area.x + 4, third, 53, 46}, back{area.right() - 57, third, 53, 46};
    key(shift, "", "Shift", 21, shift_ ? f.device().accent : kKey, [this] { shift_ = !shift_; });
    f.icon(Icon::shift, {shift.centre().x - 11, shift.centre().y - 11, 22, 22}, kWhite);
    key(back, "", "Delete", 21, kKey, erase);
    f.icon(Icon::arrow_left, {back.centre().x - 11, back.centre().y - 11, 22, 22}, kWhite);
    key({area.x + 4, bottom, 53, 46}, symbols_ ? "abc" : "123", symbols_ ? "Letters" : "Numbers and symbols", 16, kKey, [this] { symbols_ = !symbols_; shift_ = false; });
    key({area.x + 61, bottom, 36, 46}, ",", ",", 21, kKey, [type] { type(","); });
    key({area.x + 101, bottom, area.w - 212, 46}, "English", "Space", 16, kKey, [type] { type(" "); });
    key({area.right() - 107, bottom, 36, 46}, ".", ".", 21, kKey, [type] { type("."); });
    key({area.right() - 68, bottom, 64, 46}, "Enter", "Enter", 16, f.device().accent, [type] { type("\n"); });
}
} // namespace parama::ui
