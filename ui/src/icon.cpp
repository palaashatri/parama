#include "parama/ui/icon.hpp"
#include "parama/ui/path.hpp"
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
    case Icon::list: return {"M6 12h36M6 24h36M6 36h36", {}};
    case Icon::search: return {"M31 31l11 11", {{21, 21, 13}}};
    case Icon::close: return {"M11 11l26 26M37 11L11 37", {}};
    case Icon::resize: return {"M12 12l24 24M36 20v16H20", {}};
    case Icon::unpin: return {"M12 12l24 24M36 12L12 36", {}};
    case Icon::pin: return {"M24 9v30M9 24h30", {}};
    case Icon::warning: return {"M24 7l18 33H6zM24 19v10M24 34v1", {}};
    case Icon::wifi: return {"M5 19c11-10 27-10 38 0M12 27c7-6 17-6 24 0M19 34c3-3 7-3 10 0", {}};
    case Icon::bluetooth: return {"M14 15l20 18-10 9V6l10 9-20 18", {}};
    case Icon::flight: return {"M24 5l4 14 15 9v4l-15-4v9l5 4v2l-9-2-9 2v-2l5-4v-9L5 32v-4l15-9z", {}};
    case Icon::rotate: return {"M40 24a16 16 0 1 1-5-12M36 5v8h-8", {}};
    case Icon::plus: return {"M24 9v30M9 24h30", {}};
    case Icon::check: return {"M8 25l11 11L40 13", {}};
    case Icon::share: return {"M24 30V7M15 15l9-9 9 9M9 26v15h30V26", {}};
    case Icon::trash: return {"M9 13h30M18 13V7h12v6M13 13l2 28h18l2-28", {}};
    case Icon::more: return {"M8 24h6M21 24h6M34 24h6", {}};
    case Icon::chevron_up: return {"M9 30l15-15 15 15", {}};
    case Icon::shift: return {"M10 28l14-14 14 14", {}};
    case Icon::erase: return {"M16 11h27v26H16L4 24zM23 18l12 12M35 18L23 30", {}};
    case Icon::arrow_left: return {"M42 24H8M20 12L8 24l12 12", {}};
    case Icon::file: return {"M11 5h17l9 9v29H11zM28 5v9h9", {}};
    case Icon::music: return {"M17 36V9l22-4v26", {{12, 36, 5}, {34, 31, 5}}};
    case Icon::minimise: return {"M10 34h28", {}};
    case Icon::maximise: return {"M10 10h28v28H10z", {}};
    case Icon::video: return {"M6 12h26v24H6zM32 20l10-6v20l-10-6z", {}};
    case Icon::play: return {"M16 10l22 14-22 14z", {}};
    case Icon::pause: return {"M17 11v26M31 11v26", {}};
    case Icon::next: return {"M10 12l18 12-18 12zM36 12v24", {}};
    case Icon::previous: return {"M38 12L20 24l18 12zM12 12v24", {}};
    case Icon::send: return {"M7 24L41 8 31 40l-8-12zM23 28l18-20", {}};
    }
    return {"", {}};
}
} // namespace
void draw_icon(Canvas& canvas, Icon icon, Rect area, Color color, float line) {
    if (!canvas.visible(area)) return;
    const Shape s = shape(icon);
    if (icon == Icon::more) line = 6; // three square dots
    const float scale = std::min(area.w, area.h) / 48;
    const Vec2 origin{area.x + (area.w - 48 * scale) / 2, area.y + (area.h - 48 * scale) / 2};
    Path path;
    for (Outline& o : outline(s.path)) {
        for (Vec2& p : o.points) p = origin + p * scale;
        path.stroke(o.points, line * scale);
    }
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
