// Drawn, moving scenes that follow the time of day. They read nothing but the
// clock and the position of the page.
#pragma once
#include "parama/ui/canvas.hpp"
namespace parama::start {
enum class Scene { hills, sea, lights, city };
inline constexpr int kScenes = 4;
struct WallpaperState {
    Scene scene = Scene::hills;
    float hour = 18.4f;   // 0 to 24, sets the light
    float seconds = 0;    // drives clouds, stars and birds
    float shift = 0;      // sideways and downward movement of the view, in
    float rise = 0;       // layout units; near hills move further than far ones
};
void draw_wallpaper(ui::Canvas& canvas, ui::Rect area, const WallpaperState& state);
} // namespace parama::start
