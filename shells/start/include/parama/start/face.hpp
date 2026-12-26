// What a tile shows. Both shells draw tiles with this.
#pragma once
#include "parama/start/grid.hpp"
#include "parama/start/session.hpp"
#include "parama/ui/canvas.hpp"
#include "parama/ui/text.hpp"
namespace parama::start {
// compact is the smaller lettering of the tiles in the desktop's Start menu.
void draw_face(ui::Canvas& c, ui::Font& font, const ui::Device& device, const App& a, std::size_t face, Size size, ui::Rect r, bool compact = false);
} // namespace parama::start
