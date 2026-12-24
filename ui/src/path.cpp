#include "parama/ui/path.hpp"
#include <cstdlib>
namespace parama::ui {
std::vector<Outline> outline(const char* d) {
    std::vector<Outline> all;
    Outline line;
    Vec2 at, start, handle;
    bool curved = false, bad = false;
    auto finish = [&] {
        if (line.points.size() > 1) all.push_back(std::move(line));
        line = {};
    };
    auto number = [&d, &bad] {
        while (*d == ' ' || *d == ',') ++d;
        char* end = nullptr;
        const float v = std::strtof(d, &end);
        if (end == d || !std::isfinite(v)) { bad = true; return 0.0f; }
        d = end;
        return v;
    };
    char command = 0;
    while (*d && !bad) {
        while (*d == ' ') ++d;
        if (!*d) break;
        const bool letter = (*d >= 'A' && *d <= 'Z') || (*d >= 'a' && *d <= 'z');
        if (letter) command = *d++;
        else if (command == 0) break;
        const bool relative = command >= 'a';
        const Vec2 base = relative ? at : Vec2{};
        const auto point = [&] {
            const float x = number(), y = number();
            return base + Vec2{x, y};
        };
        const auto begin = [&] { if (line.points.empty()) line.points.push_back(at); };
        const auto curve = [&](Vec2 a, Vec2 b, Vec2 to) {
            begin();
            for (int i = 1; i <= 16; ++i) {
                const float t = static_cast<float>(i) / 16, u = 1 - t;
                line.points.push_back(at * (u * u * u) + a * (3 * u * u * t) + b * (3 * u * t * t) + to * (t * t * t));
            }
            handle = b;
            at = to;
        };
        bool is_curve = false;
        switch (command) {
        case 'M': case 'm': {
            const Vec2 p = point();
            if (bad) break;
            finish();
            at = start = p;
            line.points = {at};
            command = relative ? 'l' : 'L';
            break;
        }
        case 'L': case 'l': { const Vec2 p = point(); if (!bad) { begin(); at = p; line.points.push_back(at); } break; }
        case 'H': case 'h': { const float x = number(); if (!bad) { begin(); at.x = base.x + x; line.points.push_back(at); } break; }
        case 'V': case 'v': { const float y = number(); if (!bad) { begin(); at.y = base.y + y; line.points.push_back(at); } break; }
        case 'C': case 'c': {
            const Vec2 a = point(), b = point(), to = point();
            if (!bad) { curve(a, b, to); is_curve = true; }
            break;
        }
        case 'S': case 's': {
            const Vec2 a = curved ? at * 2 - handle : at, b = point(), to = point();
            if (!bad) { curve(a, b, to); is_curve = true; }
            break;
        }
        case 'Z': case 'z':
            at = start;
            if (!line.points.empty()) { line.points.push_back(at); line.closed = true; }
            finish();
            command = 0;
            break;
        default: bad = true; break;
        }
        curved = is_curve;
    }
    finish();
    return all;
}
} // namespace parama::ui
