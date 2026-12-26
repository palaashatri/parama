#include "parama/ui/text.hpp"
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_MULTIPLE_MASTERS_H
#include FT_OUTLINE_H
#include <unordered_map>
namespace parama::ui {
namespace {
struct Glyph {
    int left = 0, top = 0, width = 0, height = 0;
    float advance = 0;
    std::vector<std::uint8_t> alpha;
};
constexpr int kWeights[] = {200, 300, 400, 600, 700};
constexpr std::size_t kMaxGlyphs = 6000; // bounds memory during size animations
} // namespace
char32_t next_character(std::string_view text, std::size_t& at) {
    const auto byte = [&](std::size_t i) { return static_cast<std::uint8_t>(text[i]); };
    const std::uint8_t first = byte(at++);
    if (first < 0x80) return first;
    const int extra = first >= 0xf0 && first < 0xf5 ? 3 : first >= 0xe0 && first < 0xf0 ? 2 : first >= 0xc2 && first < 0xe0 ? 1 : 0;
    if (extra == 0 || at + static_cast<std::size_t>(extra) > text.size()) return 0xfffd;
    char32_t c = first & (0x3fu >> extra);
    for (int i = 0; i < extra; ++i) {
        const std::uint8_t b = byte(at + static_cast<std::size_t>(i));
        if ((b & 0xc0) != 0x80) return 0xfffd;
        c = c << 6 | (b & 0x3fu);
    }
    if ((extra == 2 && c < 0x800) || (extra == 3 && c < 0x10000) || c > 0x10ffff || (c >= 0xd800 && c < 0xe000)) return 0xfffd;
    at += static_cast<std::size_t>(extra);
    return c;
}
struct Font::Impl {
    FT_Library library = nullptr;
    FT_Face faces[std::size(kWeights)] = {};
    std::unordered_map<std::uint64_t, Glyph> glyphs;
    ~Impl() {
        for (FT_Face f : faces) if (f) FT_Done_Face(f);
        if (library) FT_Done_FreeType(library);
    }
    // Sizes are kept to a quarter pixel and positions to a quarter pixel, so
    // text can move and grow smoothly without filling the cache.
    const Glyph& get(char32_t c, float pixels, Weight weight, int quarter) {
        const auto size = static_cast<std::uint32_t>(std::clamp(pixels, 4.0f, 600.0f) * 4 + 0.5f);
        std::size_t w = 0;
        while (w + 1 < std::size(kWeights) && kWeights[w] < static_cast<int>(weight)) ++w;
        const std::uint64_t key = static_cast<std::uint64_t>(c) << 24 | static_cast<std::uint64_t>(size) << 8 | static_cast<std::uint64_t>(w) << 2 | static_cast<std::uint64_t>(quarter);
        if (auto it = glyphs.find(key); it != glyphs.end()) return it->second;
        if (glyphs.size() >= kMaxGlyphs) glyphs.clear();
        Glyph& g = glyphs[key];
        FT_Face face = faces[w];
        FT_Set_Char_Size(face, 0, static_cast<FT_F26Dot6>(size * 16), 72, 72);
        if (FT_Load_Char(face, c, FT_LOAD_NO_HINTING | FT_LOAD_NO_BITMAP) != 0) return g;
        g.advance = static_cast<float>(face->glyph->linearHoriAdvance) / 65536.0f;
        if (face->glyph->format != FT_GLYPH_FORMAT_OUTLINE) return g;
        FT_Outline_Translate(&face->glyph->outline, quarter * 16, 0);
        if (FT_Render_Glyph(face->glyph, FT_RENDER_MODE_NORMAL) != 0) return g;
        const FT_Bitmap& b = face->glyph->bitmap;
        if (b.pixel_mode != FT_PIXEL_MODE_GRAY || b.pitch < 0) return g;
        g.left = face->glyph->bitmap_left;
        g.top = face->glyph->bitmap_top;
        g.width = static_cast<int>(b.width);
        g.height = static_cast<int>(b.rows);
        for (unsigned y = 0; y < b.rows; ++y)
            g.alpha.insert(g.alpha.end(), b.buffer + y * static_cast<unsigned>(b.pitch), b.buffer + y * static_cast<unsigned>(b.pitch) + b.width);
        return g;
    }
};
Font::Font(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
Font::~Font() = default;
std::unique_ptr<Font> Font::open(std::span<const std::uint8_t> bytes) {
    auto impl = std::make_unique<Impl>();
    if (bytes.empty() || FT_Init_FreeType(&impl->library) != 0) { impl->library = nullptr; return nullptr; }
    for (std::size_t i = 0; i < std::size(kWeights); ++i) {
        if (FT_New_Memory_Face(impl->library, bytes.data(), static_cast<FT_Long>(bytes.size()), 0, &impl->faces[i]) != 0) {
            impl->faces[i] = nullptr;
            return nullptr;
        }
        FT_Fixed weight = kWeights[i] * 65536; // the font's only axis
        if (!FT_IS_SCALABLE(impl->faces[i]) || FT_Set_Var_Design_Coordinates(impl->faces[i], 1, &weight) != 0) return nullptr;
    }
    return std::unique_ptr<Font>(new Font(std::move(impl)));
}
float Font::width(std::string_view text, const TextStyle& style) {
    // Measured at a fixed size, so layout is the same at every screen scale.
    float x = 0;
    for (std::size_t at = 0; at < text.size();)
        x += impl_->get(next_character(text, at), 64, style.weight, 0).advance * style.size / 64 + style.tracking;
    return x;
}
float Font::draw(Canvas& canvas, std::string_view text, float x, float y, const TextStyle& style) {
    const float pixels = style.size * canvas.scale();
    for (std::size_t at = 0; at < text.size();) {
        const char32_t c = next_character(text, at);
        const Vec2 p = canvas.to_pixels({x, y});
        const float left = std::floor(p.x);
        const Glyph& g = impl_->get(c, pixels, style.weight, static_cast<int>((p.x - left) * 4) & 3);
        if (!g.alpha.empty())
            canvas.mask(static_cast<int>(left) + g.left, static_cast<int>(std::lround(p.y)) - g.top, g.width, g.height, g.alpha.data(), style.color);
        x += g.advance / canvas.scale() + style.tracking;
    }
    return x;
}
std::vector<std::string> Font::wrap(std::string_view text, float max_width, int max_lines, const TextStyle& style) {
    std::vector<std::string> lines;
    std::string line;
    bool cut = false;
    for (std::size_t at = 0; at < text.size() && !cut;) {
        std::size_t end = text.find_first_of(" \n", at);
        if (end == std::string_view::npos) end = text.size();
        const std::string word(text.substr(at, end - at));
        const std::string joined = line.empty() ? word : line + " " + word;
        if (line.empty() || width(joined, style) <= max_width) line = joined;
        else if (static_cast<int>(lines.size()) + 1 < max_lines) { lines.push_back(line); line = word; }
        else { line = joined; cut = true; }
        if (end < text.size() && text[end] == '\n' && !cut) {
            if (static_cast<int>(lines.size()) + 1 < max_lines) { lines.push_back(line); line.clear(); }
            else cut = end + 1 < text.size();
        }
        at = end + 1;
    }
    if (max_lines < 1) return {};
    if (cut || width(line, style) > max_width) { // drop whole characters until the ellipsis fits
        while (!line.empty() && width(line + "…", style) > max_width) {
            while (line.size() > 1 && (static_cast<std::uint8_t>(line.back()) & 0xc0) == 0x80) line.pop_back();
            line.pop_back();
        }
        while (!line.empty() && line.back() == ' ') line.pop_back();
        line += "…";
    }
    if (!line.empty()) lines.push_back(line);
    return lines;
}
} // namespace parama::ui
