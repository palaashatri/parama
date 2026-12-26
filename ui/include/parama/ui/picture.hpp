// The built-in still pictures: flat landscapes, used as sample photos and as a
// wallpaper that does not move. They cover any area, cropping the edges.
#pragma once
#include "parama/ui/canvas.hpp"
namespace parama::ui {
inline constexpr int kPictures = 9;
void draw_picture(Canvas& canvas, Rect area, int variant);
// The evening landscape behind the lock screen (tall) and the desktop (wide).
void draw_landscape(Canvas& canvas, Rect area);
} // namespace parama::ui
