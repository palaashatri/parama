// Shared by the host tests: a check that prints its line, the font, and helpers
// for looking at pixels.
#pragma once
#include <cstdio>
#include <memory>
#include <string>
#include <string_view>
#include <vector>
#include "parama/ui/text.hpp"
inline int failures = 0;
#define CHECK(condition) do { if (!(condition)) { ++failures; std::printf("FAIL %s:%d: %s\n", __FILE_NAME__, __LINE__, #condition); } } while (false)
constexpr float kFrame = 1.0f / 60;
inline std::vector<std::uint8_t> read_bytes(const char* path) {
    std::vector<std::uint8_t> bytes;
    if (std::FILE* file = std::fopen(path, "rb")) {
        std::uint8_t part[65536];
        for (std::size_t n; (n = std::fread(part, 1, sizeof part, file)) > 0;) bytes.insert(bytes.end(), part, part + n);
        std::fclose(file);
    }
    return bytes;
}
inline std::uint32_t pixel(const parama::ui::Surface& s, float x, float y) { return s.row(static_cast<int>(y))[static_cast<int>(x)]; }
// How many pixels of an area differ between two frames.
inline int differences(const parama::ui::Surface& a, const parama::ui::Surface& b, parama::ui::Rect area = {0, 0, 10000, 10000}) {
    int count = 0;
    for (int y = std::max(0, static_cast<int>(area.y)); y < std::min(a.height(), static_cast<int>(area.bottom())); ++y)
        for (int x = std::max(0, static_cast<int>(area.x)); x < std::min(a.width(), static_cast<int>(area.right())); ++x)
            count += a.row(y)[x] != b.row(y)[x];
    return count;
}
