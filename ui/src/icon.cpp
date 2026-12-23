#include "parama/ui/icon.hpp"
#include <cstdlib>
#include <string>
namespace parama::ui {
namespace {
struct Shape {
    const char* path;                         // M L H V C Z, and lower case for relative
    struct Ring { float x, y, r; } rings[2];
};
Shape shape(Icon icon) {
    switch (icon) {
    case Icon::phone: return {"M10 7h8l4 11-6 4c2 5 5 8 10 10l4-6 11 4v8c0 2-2 3-4 3C21 41 7 27 7 11c0-2 1-4 3-4z", {}};
    case Icon::messages: return {"M6 9h36v24H22l-9 8v-8H6z", {}};
    case Icon::calendar: return {"M7 11h34v30H7zM7 20h34M16 6v9M32 6v9", {}};
    case Icon::files: return {"M6 12h14l4 6h18v21H6z", {}};
    case Icon::calculator: return {"M8 14h12M14 8v12M28 14h12M10 30l8 8M18 30l-8 8M28 31h12M28 37h12", {}};
    case Icon::notes: return {"M10 6h28v36H10zM17 16h14M17 24h14M17 32h8", {}};
    case Icon::browser: return {"M7 24h34M24 7c-11 11-11 23 0 34M24 7c11 11 11 23 0 34", {{24, 24, 17}}};
    case Icon::settings: return {"M6 14h20M36 14h6M6 34h6M22 34h20", {{31, 14, 5}, {17, 34, 5}}};
    case Icon::photos: return {"M6 9h36v30H6zM6 33l11-11 9 9 6-6 10 10", {{32, 17, 3}}};
    case Icon::clock: return {"M24 13v11l8 6", {{24, 24, 17}}};
    case Icon::camera: return {"M6 14h9l4-5h10l4 5h9v25H6z", {{24, 26, 8}}};
    case Icon::habits: return {"M7 24l11 11L41 12", {}};
    case Icon::back: return {"M42 24H8M22 10L8 24l14 14", {}};
    case Icon::list: return {"M7 13h34M7 24h34M7 35h34", {}};
    case Icon::search: return {"M31 31l11 11", {{21, 21, 13}}};
    case Icon::close: return {"M11 11l26 26M37 11L11 37", {}};
    case Icon::resize: return {"M12 12l24 24M36 20v16H20", {}};
    case Icon::unpin: return {"M12 12l24 24M36 12L12 36", {}};
    case Icon::pin: return {"M24 9v30M9 24h30", {}};
    case Icon::warning: return {"M24 7l18 33H6zM24 19v10M24 34v1", {}};
    }
    return {"", {}};
}
// Reads only the constant strings above.
void add_strokes(Path& out, const char* d, Vec2 origin, float scale, float width) {
    std::vector<Vec2> line;
    Vec2 at, start;
    auto place = [&](Vec2 p) { return origin + p * scale; };
    auto finish = [&] { if (line.size() > 1) out.stroke(line, width); line.clear(); };
    char command = 0;
    auto number = [&d] {
        while (*d == ' ' || *d == ',') ++d;
        char* end = nullptr;
        const float v = std::strtof(d, &end);
        d = end;
        return v;
    };
    while (*d) {
        while (*d == ' ') ++d;
        if ((*d >= 'A' && *d <= 'Z') || (*d >= 'a' && *d <= 'z')) command = *d++;
        const Vec2 base = command >= 'a' ? at : Vec2{};
        switch (command) {
        case 'M': case 'm': finish(); at = start = base + Vec2{number(), 0}; at.y = start.y = base.y + number(); line = {place(at)}; command = command == 'M' ? 'L' : 'l'; break;
        case 'L': case 'l': { const float x = number(), y = number(); at = base + Vec2{x, y}; line.push_back(place(at)); break; }
        case 'H': case 'h': at.x = base.x + number(); line.push_back(place(at)); break;
        case 'V': case 'v': at.y = base.y + number(); line.push_back(place(at)); break;
        case 'C': case 'c': {
            Vec2 p[3];
            for (Vec2& q : p) { q.x = base.x + number(); q.y = base.y + number(); }
            for (int i = 1; i <= 12; ++i) {
                const float t = static_cast<float>(i) / 12, u = 1 - t;
                line.push_back(place(at * (u * u * u) + p[0] * (3 * u * u * t) + p[1] * (3 * u * t * t) + p[2] * (t * t * t)));
            }
            at = p[2];
            break;
        }
        case 'Z': case 'z': at = start; line.push_back(place(at)); finish(); line = {place(at)}; command = 0; break;
        default: return;
        }
    }
    finish();
}
} // namespace
void draw_icon(Canvas& canvas, Icon icon, Rect area, Color color, float line) {
    if (!canvas.visible(area)) return;
    const Shape s = shape(icon);
    const float scale = std::min(area.w, area.h) / 48;
    const Vec2 origin{area.x + (area.w - 48 * scale) / 2, area.y + (area.h - 48 * scale) / 2};
    Path path;
    add_strokes(path, s.path, origin, scale, line * scale);
    for (auto ring : s.rings) {
        if (ring.r == 0) continue;
        std::vector<Vec2> loop;
        for (int i = 0; i <= 40; ++i) {
            const float a = static_cast<float>(i) * 0.15707963f;
            loop.push_back(origin + Vec2{ring.x + ring.r * std::cos(a), ring.y + ring.r * std::sin(a)} * scale);
        }
        path.stroke(loop, line * scale);
    }
    canvas.fill(path, color);
}
} // namespace parama::ui
