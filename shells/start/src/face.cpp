// What a tile shows, as on the design board: white for something new, an
// outline for an app that stopped, otherwise the accent.
#include "internal.hpp"
namespace parama::start {
using namespace ui;
namespace {
constexpr Color kWhite = rgb(0xffffff), kBlack = rgb(0x000000);
}
void draw_face(Canvas& c, Font& font, const Device& device, const App& a, std::size_t index, Size size, Rect r, bool compact) {
    const Face& f = a.faces[std::min(index, a.faces.size() - 1)];
    const bool fresh = a.state == Attention::fresh, stopped = a.state == Attention::stopped;
    const Color ink = fresh ? kBlack : kWhite;
    const float scale = device.text_scale;
    if (stopped) { c.fill(r, kBlack); c.outline(r, 3, kWhite); }
    else c.fill(r, fresh ? kWhite : a.clear && device.start_wallpaper ? kBlack.with_alpha(0.42f) : device.accent);
    if (size == Size::small) {
        const float icon = compact ? 40 : std::min(r.w, r.h) * 0.506f;
        draw_icon(c, stopped ? Icon::warning : a.icon, {r.centre().x - icon / 2, r.centre().y - icon / 2, icon, icon}, ink, 3);
        return;
    }
    auto style = [&](float points, Weight weight, float spacing = 0) { return TextStyle{points * scale, weight, ink, spacing}; };
    auto write = [&](std::string_view text, float x, float baseline, const TextStyle& s) { font.draw(c, text, x, baseline, s); };
    auto write_right = [&](std::string_view text, float right, float baseline, const TextStyle& s) { font.draw(c, text, right - font.width(text, s), baseline, s); };
    auto first_line = [&](std::string_view text, float width, const TextStyle& s) {
        const auto lines = font.wrap(text, width, 1, s);
        return lines.empty() ? std::string() : lines[0];
    };
    // Up to as many wrapped lines as fit above the name.
    auto paragraph = [&](std::string_view text, float x, float baseline, float width, float leading, const TextStyle& s) {
        const float last = r.bottom() - 36;
        const int lines = std::max(1, static_cast<int>((last - baseline) / leading) + 1);
        for (const auto& line : font.wrap(text, width, lines, s)) { write(line, x, baseline, s); baseline += leading; }
    };
    const TextStyle name = style(17, Weight::regular);
    const float pad = compact ? 10.0f : 12.0f, label = r.bottom() - 17;
    if (stopped) {
        write(first_line(a.name + " stopped", r.w - 26, style(22, Weight::bold)), r.x + 13, r.y + 33 * scale, style(22, Weight::bold));
        const std::string said = (a.saved.empty() ? std::string() : a.saved + " ") + "Everything else is still running.";
        const float leading = 21.3f * scale;
        float y = r.y + 59 * scale;
        const int lines = std::max(1, static_cast<int>((r.bottom() - 40 - y) / leading) + 1);
        for (const auto& line : font.wrap(said, r.w - 26, lines, name)) { write(line, r.x + 13, y, name); y += leading; }
        write("Tap to open again", r.x + 13, r.bottom() - 18, name);
        return;
    }
    if (f.picture >= 0) {
        draw_picture(c, r, f.picture);
        font.draw(c, a.name, r.x + 14, r.bottom() - 15, {17 * scale, Weight::regular, kWhite});
        return;
    }
    const bool is_clock = f.big == "@clock";
    const std::string& big = is_clock ? device.clock : f.big;
    const std::string& title = is_clock ? device.date : f.title;
    const bool roomy = size != Size::medium, large = size == Size::large;
    if (is_clock && roomy) {
        const TextStyle digits = style(large ? 120 : 98, Weight::thin, -2);
        write(big, r.x + 9, r.y + digits.size * 0.80f + 6, digits);
        write(first_line(title, r.w - 2 * pad, style(22, Weight::light)), r.x + pad, label, style(22, Weight::light));
        return;
    }
    float right = r.right() - 14;
    if (compact && size == Size::wide && !title.empty()) { // the date up in the corner
        if (!big.empty()) {
            const TextStyle digits = style(84, Weight::thin, -2);
            write_right(big, r.right() - 12, r.y + 69, digits);
            right -= font.width(big, digits) + 10;
        }
        const float x = r.x + pad;
        write(first_line(title, right - x, style(22, Weight::semibold)), x, r.y + 30 * scale, style(22, Weight::semibold));
        write(first_line(f.body.substr(0, f.body.find('\n')), right - x, style(18, Weight::regular)), x, r.y + 56 * scale, style(18, Weight::regular));
        write(a.name, x, label + 2, name);
        return;
    }
    if (!big.empty()) {
        const TextStyle digits = style(large ? 150 : roomy ? 104 : 74, Weight::thin, roomy ? -4.0f : -2.0f);
        write_right(big, r.right() - (roomy ? 14 : pad), large ? r.bottom() - 17 : roomy ? r.y + 155 : label, digits);
        if (roomy) right -= font.width(big, digits) + 10;
    }
    if (roomy && !f.corner.empty()) write_right(f.corner, r.right() - 14, r.y + 28 * scale, style(18, Weight::regular));
    const float x = r.x + (roomy ? 14.0f : pad), width = (big.empty() ? r.right() - pad : right) - x;
    if (title.empty() && f.body.empty() && big.empty()) draw_icon(c, a.icon, {r.x + pad, r.y + pad, compact ? 46.0f : 52.0f, compact ? 46.0f : 52.0f}, ink, 3);
    else if (title.empty()) paragraph(f.body, x, r.y + 29.6f * scale, width, 23.75f * scale, style(19, Weight::regular));
    else if (large) {
        write(first_line(title, width, style(38, Weight::light)), x, r.y + 56 * scale, style(38, Weight::light));
        paragraph(f.body, x, r.y + 94 * scale, width, 34 * scale, style(26, Weight::light));
    } else if (roomy) {
        write(first_line(title, width, style(24, Weight::semibold)), x, r.y + 33 * scale, style(24, Weight::semibold));
        paragraph(f.body, x, r.y + 56 * scale, width, 21 * scale, style(18, Weight::regular));
    } else {
        const TextStyle heading = style(compact ? 19.0f : 20.0f, Weight::bold);
        write(first_line(title, width, heading), x, r.y + (compact ? 27 : 30) * scale, heading);
        TextStyle body = name;
        if (compact) body.tracking = -0.15f; // standing in for kerning, so lines break as designed
        paragraph(f.body, x, r.y + (compact ? 49 : 53.8f) * scale, width, 21.25f * scale, body);
    }
    write(a.name, x, label, name);
    if (a.count > 0 && !a.quiet) write_right(std::to_string(a.count), r.right() - pad, label + 0.6f, style(compact ? 28 : 32, Weight::light));
}
} // namespace parama::start
