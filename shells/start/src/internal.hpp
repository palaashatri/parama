// Shared by the parts of the phone's shell.
#pragma once
#include <algorithm>
#include <cmath>
#include "parama/start/shell.hpp"
#include "parama/ui/picture.hpp"
namespace parama::start {
// The design's measurements, on a screen 390 units wide.
constexpr float kStatus = 36, kNav = 52, kMargin = 14, kGap = 10, kTop = kStatus + 6;
constexpr float kRow = 53, kListTop = 131, kEntry = 230;
void draw_face(ui::Canvas& c, ui::Font& font, const ui::Device& device, const App& a, std::size_t face, Size size, ui::Rect r);
} // namespace parama::start
