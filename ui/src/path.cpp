#include "parama/ui/path.hpp"
#include <cmath>
#include <cstdlib>
namespace parama::ui {
namespace {
// The points of SVG's "A" command: part of an ellipse from one point to
// another, worked out from its centre as the SVG standard describes.
void arc(std::vector<Vec2>& points, Vec2 from, Vec2 to, float rx, float ry, float turn, bool large, bool sweep) {
    if (rx < 1e-4f || ry < 1e-4f || rx > 1e5f || ry > 1e5f) { points.push_back(to); return; }
    const float c = std::cos(turn), s = std::sin(turn);
    const Vec2 half = (from - to) * 0.5f;
    const Vec2 p{c * half.x + s * half.y, c * half.y - s * half.x};
    const float short_by = p.x * p.x / (rx * rx) + p.y * p.y / (ry * ry);
    if (short_by > 1) { rx *= std::sqrt(short_by); ry *= std::sqrt(short_by); }
    const float below = rx * rx * p.y * p.y + ry * ry * p.x * p.x;
    if (below <= 0) return; // it ends where it starts
    const float k = std::sqrt(std::max(0.0f, (rx * rx * ry * ry - below) / below)) * (large == sweep ? -1.0f : 1.0f);
    const Vec2 centre{k * rx * p.y / ry, -k * ry * p.x / rx};
    const Vec2 middle = (from + to) * 0.5f;
    const Vec2 origin = middle + Vec2{c * centre.x - s * centre.y, s * centre.x + c * centre.y};
    const float start = std::atan2((p.y - centre.y) / ry, (p.x - centre.x) / rx);
    float span = std::atan2((-p.y - centre.y) / ry, (-p.x - centre.x) / rx) - start;
    if (sweep && span < 0) span += 6.2831853f;
    if (!sweep && span > 0) span -= 6.2831853f;
    constexpr int steps = 48;
    for (int i = 1; i < steps; ++i) {
        const float a = start + span * static_cast<float>(i) / steps;
        const Vec2 q{rx * std::cos(a), ry * std::sin(a)};
        points.push_back(origin + Vec2{c * q.x - s * q.y, s * q.x + c * q.y});
    }
    points.push_back(to);
}
} // namespace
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
    // A flag is one digit, which may be run together with what follows.
    auto flag = [&d, &bad] {
        while (*d == ' ' || *d == ',') ++d;
        if (*d != '0' && *d != '1') { bad = true; return false; }
        return *d++ == '1';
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
        case 'A': case 'a': {
            const float rx = std::fabs(number()), ry = std::fabs(number()), turn = number();
            const bool large = flag(), sweep = flag();
            const Vec2 to = point();
            if (!bad) { begin(); arc(line.points, at, to, rx, ry, turn * 3.14159265f / 180, large, sweep); at = to; }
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
