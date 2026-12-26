// Outlines written the way SVG writes them: M L H V C S Z, and lower case for
// relative. Enough for the built-in icons and pictures.
#pragma once
#include <vector>
#include "parama/ui/geometry.hpp"
namespace parama::ui {
struct Outline {
    std::vector<Vec2> points;
    bool closed = false;
};
// Stops at the first thing it does not understand.
std::vector<Outline> outline(const char* d);
} // namespace parama::ui
