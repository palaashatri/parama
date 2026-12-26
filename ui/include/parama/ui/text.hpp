// Text drawn with FreeType. Letters are placed one by one, which is right for
// Latin, Greek and Cyrillic; scripts that need shaping will use HarfBuzz.
#pragma once
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include "parama/ui/canvas.hpp"
namespace parama::ui {
enum class Weight { thin = 200, light = 300, regular = 400, semibold = 600, bold = 700 };
struct TextStyle {
    float size = 17;
    Weight weight = Weight::regular;
    Color color = rgb(0xffffff);
    float tracking = 0;
};
class Font {
public:
    // The bytes must outlive the font. Null if they are not a usable font.
    static std::unique_ptr<Font> open(std::span<const std::uint8_t> bytes);
    ~Font();
    Font(const Font&) = delete;
    Font& operator=(const Font&) = delete;
    float width(std::string_view text, const TextStyle& style);
    // Draws with the baseline at y and returns the end position.
    float draw(Canvas& canvas, std::string_view text, float x, float y, const TextStyle& style);
    // Breaks at spaces, and shortens the last line with an ellipsis if needed.
    std::vector<std::string> wrap(std::string_view text, float max_width, int max_lines, const TextStyle& style);
private:
    struct Impl;
    explicit Font(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};
// The next character of UTF-8 text; malformed bytes become U+FFFD, one each.
char32_t next_character(std::string_view text, std::size_t& at);
} // namespace parama::ui
