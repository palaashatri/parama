#include "parama/start/wallpaper.hpp"
#include "parama/ui/motion.hpp"
#include "parama/ui/picture.hpp"
namespace parama::start {
using namespace ui;
namespace {
struct Light { float hour; Color top, low, sun, cloud, hills[4]; float stars; };
// Colours at fixed hours; everything between is mixed.
constexpr Light kLights[] = {
    {0, rgb(0x070918), rgb(0x1b2150), rgb(0xf4efd6), rgb(0x2a3060), {rgb(0x20285c), rgb(0x171c44), rgb(0x10132f), rgb(0x090a1c)}, 1},
    {4.8f, rgb(0x0b0e26), rgb(0x2b2d62), rgb(0xf4efd6), rgb(0x3a3b70), {rgb(0x2a2f66), rgb(0x1d2150), rgb(0x141738), rgb(0x0b0c20)}, 0.8f},
    {6.4f, rgb(0x5a6fae), rgb(0xf5b8a4), rgb(0xffe9c8), rgb(0xf9d3c6), {rgb(0xb07a90), rgb(0x7c587f), rgb(0x4c3c62), rgb(0x2a2340)}, 0.1f},
    {9, rgb(0x4f95d1), rgb(0xcfe7ee), rgb(0xfffbe6), rgb(0xffffff), {rgb(0x86b2c0), rgb(0x5b8f8e), rgb(0x3b6b60), rgb(0x21443f)}, 0},
    {15.5f, rgb(0x4a8fcf), rgb(0xd6e8e6), rgb(0xfffbe6), rgb(0xffffff), {rgb(0x8bb0b4), rgb(0x628f7f), rgb(0x416b53), rgb(0x244536)}, 0},
    {17.6f, rgb(0x6b7fb8), rgb(0xf8cf9a), rgb(0xfff1d6), rgb(0xfbe0c4), {rgb(0xc98a76), rgb(0x8c5a6b), rgb(0x553a5c), rgb(0x2c2140)}, 0},
    {18.6f, rgb(0x5b4a8c), rgb(0xf3a26f), rgb(0xfff1d6), rgb(0xf0b494), {rgb(0xb8605a), rgb(0x74405f), rgb(0x3f2749), rgb(0x1f132e)}, 0.12f},
    {20, rgb(0x15163c), rgb(0x5b3f78), rgb(0xf4efd6), rgb(0x54427c), {rgb(0x4b3a74), rgb(0x32295a), rgb(0x1f1a3d), rgb(0x100d22)}, 0.75f},
    {24, rgb(0x070918), rgb(0x1b2150), rgb(0xf4efd6), rgb(0x2a3060), {rgb(0x20285c), rgb(0x171c44), rgb(0x10132f), rgb(0x090a1c)}, 1},
};
Light light_at(float hour) {
    std::size_t i = 1;
    while (i + 1 < std::size(kLights) && kLights[i].hour < hour) ++i;
    const Light &a = kLights[i - 1], &b = kLights[i];
    const float t = clamp01((hour - a.hour) / (b.hour - a.hour));
    Light l{hour, mix(a.top, b.top, t), mix(a.low, b.low, t), mix(a.sun, b.sun, t), mix(a.cloud, b.cloud, t), {}, mix(a.stars, b.stars, t)};
    for (std::size_t k = 0; k < 4; ++k) l.hills[k] = mix(a.hills[k], b.hills[k], t);
    return l;
}
// A repeatable 0..1 value for each n.
float noise(std::uint32_t n) {
    n = (n ^ 61u) ^ (n >> 16); n *= 9u; n ^= n >> 4; n *= 0x27d4eb2du; n ^= n >> 15;
    return static_cast<float>(n & 0xffffffu) / 16777215.0f;
}
float wrapped(float v, float size) { return v - std::floor(v / size) * size; }
void hill(Canvas& c, Rect a, float base, float height, float step, float shift, std::uint32_t seed, bool peaks, Color color) {
    // Ridge points stay fixed in the landscape, so moving the view slides them.
    std::vector<Vec2> line;
    const int first = static_cast<int>(std::floor(shift / step)) - 1, count = static_cast<int>(a.w / step) + 4;
    auto ridge = [&](int i) {
        const float tall = (i & 1) ? 0.55f + 0.45f * noise(seed + static_cast<std::uint32_t>(i + 4096)) : 0.35f * noise(seed + static_cast<std::uint32_t>(i + 9000));
        return Vec2{a.x + static_cast<float>(i) * step - shift + (noise(seed + static_cast<std::uint32_t>(i + 300)) - 0.5f) * step * 0.5f, base - height * tall};
    };
    for (int i = 0; i < count; ++i) {
        const Vec2 p = ridge(first + i);
        if (peaks) { line.push_back(p); continue; }
        const Vec2 q = ridge(first + i + 1);
        for (int k = 0; k < 10; ++k) {
            const float t = static_cast<float>(k) / 10;
            line.push_back({mix(p.x, q.x, t), mix(p.y, q.y, (1 - std::cos(t * 3.14159265f)) / 2)});
        }
    }
    line.push_back({a.right() + step * 3, a.bottom() + 4});
    line.push_back({a.x - step * 3, a.bottom() + 4});
    Path path;
    path.add(std::move(line));
    c.fill(path, color);
}
struct Sky { Light light; bool day; Vec2 disc; };
Sky draw_sky(Canvas& c, Rect a, const WallpaperState& s) {
    const float hour = wrapped(s.hour, 24);
    const Light l = light_at(hour);
    c.gradient({a.x, a.y, a.w, a.h * 0.68f}, l.top, l.low);
    c.fill({a.x, a.y + a.h * 0.68f, a.w, a.h * 0.32f}, l.low);
    if (l.stars > 0.02f) {
        for (std::uint32_t i = 0; i < 90; ++i) {
            const float x = a.x + wrapped(noise(i * 3 + 1) * a.w * 1.2f - s.shift * 0.05f, a.w * 1.2f) - a.w * 0.1f, y = a.y + noise(i * 3 + 2) * a.h * 0.55f;
            const float twinkle = 0.55f + 0.45f * std::sin(s.seconds * (0.6f + noise(i + 700)) + static_cast<float>(i));
            const float size = 0.8f + 1.5f * noise(i * 3 + 3);
            c.fill(Rect{x, y, size, size}, rgb(0xffffff).with_alpha(l.stars * twinkle));
        }
        const float period = wrapped(s.seconds, 17); // now and then a shooting star
        if (period < 0.9f && l.stars > 0.5f) {
            const auto n = static_cast<std::uint32_t>(s.seconds / 17);
            const Vec2 from{a.x + a.w * (0.15f + 0.5f * noise(n + 40)), a.y + a.h * (0.06f + 0.16f * noise(n + 50))};
            const Vec2 head = from + Vec2{190, 80} * ease_out(period / 0.9f);
            Path trail;
            trail.stroke({head - Vec2{46, 19}, head}, 1.6f);
            c.fill(trail, rgb(0xffffff).with_alpha(1 - period / 0.9f));
        }
    }
    // The sun crosses from 6 to 19, the moon through the night.
    const bool day = hour > 5.6f && hour < 19.3f;
    const float along = day ? (hour - 5.6f) / 13.7f : wrapped(hour - 19.3f, 24) / 10.3f;
    const Vec2 disc{a.x + a.w * (0.06f + 0.88f * along) - s.shift * 0.04f, a.y + a.h * (0.60f - 0.46f * std::sin(along * 3.14159265f)) + s.rise * 0.06f};
    Path sun;
    const float radius = day ? 40 : 26;
    sun.circle(disc, radius);
    c.fill(sun, l.sun);
    if (!day) { Path shade; shade.circle(disc + Vec2{11, -7}, radius * 0.86f); c.fill(shade, mix(l.top, l.low, clamp01((disc.y - a.y) / (a.h * 0.68f)))); }
    for (std::uint32_t i = 0; i < 5; ++i) { // clouds: three overlapping rounds on a flat base
        const float size = 20 + 22 * noise(i + 60), span = a.w + size * 8;
        const float x = a.x - size * 4 + wrapped(noise(i + 80) * span + s.seconds * (2.2f + 3 * noise(i + 90)) - s.shift * 0.12f, span);
        const float y = a.y + a.h * (0.10f + 0.34f * noise(i + 70));
        Canvas sky = c.clipped({a.x, a.y, a.w, y + size * 0.42f - a.y});
        Path cloud;
        cloud.circle({x - size, y}, size * 0.62f);
        cloud.circle({x, y - size * 0.22f}, size * 0.9f);
        cloud.circle({x + size * 1.05f, y}, size * 0.7f);
        sky.fill(cloud, l.cloud.with_alpha(0.62f));
    }
    return {l, day, disc};
}
void draw_hills(Canvas& c, Rect a, const WallpaperState& s) {
    const auto [l, day, disc] = draw_sky(c, a, s);
    const float drop = s.rise;
    hill(c, a, a.y + a.h * 0.70f + drop * 0.10f, a.h * 0.26f, 74, s.shift * 0.15f + 40, 11, true, l.hills[0]);
    hill(c, a, a.y + a.h * 0.78f + drop * 0.18f, a.h * 0.21f, 92, s.shift * 0.30f + 10, 57, true, l.hills[1]);
    if (day) { // a few birds, crossing slowly
        const float flight = wrapped(s.seconds * 14, a.w + 260) - 120;
        for (std::uint32_t i = 0; i < 5; ++i) {
            const Vec2 p{a.x + flight - static_cast<float>(i) * 17, a.y + a.h * 0.42f + 9 * noise(i + 5) + static_cast<float>(i) * 5 + 5 * std::sin(s.seconds + static_cast<float>(i))};
            const float flap = 3.2f * std::sin(s.seconds * 7 + static_cast<float>(i) * 1.7f);
            Path bird;
            bird.stroke({p + Vec2{-6, -flap}, p, p + Vec2{6, -flap}}, 1.5f);
            c.fill(bird, l.hills[2]);
        }
    }
    hill(c, a, a.y + a.h * 0.88f + drop * 0.30f, a.h * 0.14f, 130, s.shift * 0.55f + 30, 101, false, l.hills[2]);
    hill(c, a, a.y + a.h * 0.99f + drop * 0.45f, a.h * 0.13f, 170, s.shift * 0.85f, 211, false, l.hills[3]);
}
void draw_sea(Canvas& c, Rect a, const WallpaperState& s) {
    const auto [l, day, disc] = draw_sky(c, a, s);
    const float horizon = a.y + a.h * 0.56f + s.rise * 0.1f, depth = a.bottom() - horizon;
    const Color far = mix(l.low, l.top, 0.45f), near = mix(l.hills[3], l.top, 0.25f);
    c.gradient({a.x, horizon, a.w, depth + 1}, far, near);
    // The sun or moon broken up on the water, drawn between the waves.
    const Vec2 light_at_sea = disc;
    const Color sun = l.sun;
    auto glints = [&](float from, float to) {
        for (std::uint32_t i = 0; i < 40; ++i) {
            const float down = static_cast<float>(i) / 40, y = horizon + 3 + down * down * depth * 0.95f;
            const float width = (12 + 60 * down) * (0.45f + 0.55f * std::sin(s.seconds * (0.9f + noise(i + 20)) + static_cast<float>(i) * 1.9f));
            if (y < from || y >= to || width <= 1) continue;
            const float x = light_at_sea.x + (noise(i + 33) - 0.5f) * 34 * (0.3f + down) + 3 * std::sin(s.seconds * 0.8f + static_cast<float>(i));
            c.fill(Rect{x - width / 2, y, width, 1.4f + 2.6f * down}, sun.with_alpha(0.5f * (1 - 0.7f * down)));
        }
    };
    auto wave_top = [&](std::uint32_t k) { const float down = static_cast<float>(k + 1) / 6.5f; return horizon + depth * down * down * 0.92f + 5; };
    glints(horizon, wave_top(0));
    for (std::uint32_t k = 0; k < 6; ++k) {
        const float down = static_cast<float>(k + 1) / 6.5f, y = wave_top(k);
        const float tall = 2 + 11 * down, length = 46 + 150 * down, flow = s.seconds * (7 + 15 * down) * ((k & 1) ? -1.0f : 1.0f) + s.shift * (0.2f + down);
        if (k == 2) { // a small boat, sitting on this wave
            const float x = a.x + wrapped(a.w * 0.2f + s.seconds * 3.5f - s.shift * 0.4f, a.w + 120) - 60;
            const float bob = tall * 0.5f * std::sin((x + flow) / length * 6.2831853f), lean = 0.06f * std::cos(s.seconds * 1.1f);
            auto at = [&](float u, float v) { return Vec2{x + u - v * lean, y + bob - 1 + v + u * lean}; };
            Path sail, hull;
            sail.add({at(-1, -8), at(-1, -44), at(-22, -8)});
            sail.add({at(3, -8), at(3, -36), at(17, -8)});
            hull.add({at(-25, -5), at(22, -5), at(14, 5), at(-18, 5)});
            c.fill(sail, mix(l.cloud, rgb(0xffffff), 0.5f));
            c.fill(hull, l.hills[2]);
        }
        std::vector<Vec2> top;
        for (float x = a.x - 8; x < a.right() + 12; x += 8)
            top.push_back({x, y + tall * 0.5f * std::sin((x + flow) / length * 6.2831853f) + tall * 0.22f * std::sin((x - flow * 0.6f) / length * 14.3f)});
        top.push_back({a.right() + 12, a.bottom() + 4});
        top.push_back({a.x - 8, a.bottom() + 4});
        Path wave;
        wave.add(std::move(top));
        c.fill(wave, mix(far, near, down).with_alpha(0.55f));
        glints(y + tall, k < 5 ? wave_top(k + 1) : a.bottom());
    }
}
void draw_lights(Canvas& c, Rect a, const WallpaperState& s) {
    WallpaperState night = s;
    const float hour = wrapped(s.hour, 24);
    if (hour > 5 && hour < 20) night.hour = 21.5f; // these only show in the dark
    const auto [l, day, disc] = draw_sky(c, a, night);
    constexpr Color kCurtains[] = {rgb(0x3df0a2), rgb(0x35c8e6), rgb(0xa06bff)};
    constexpr float kStrip = 2;
    for (std::uint32_t k = 0; k < 3; ++k) {
        const float phase = static_cast<float>(k) * 2.1f, speed = 0.16f + 0.05f * static_cast<float>(k);
        for (float x = a.x; x < a.right(); x += kStrip) {
            const float u = (x + s.shift * 0.2f) / a.w;
            const float foot = a.y + a.h * (0.44f - 0.075f * static_cast<float>(k)) + 44 * std::sin(u * 4.2f + s.seconds * speed + phase) + 16 * std::sin(u * 11 - s.seconds * speed * 1.7f + phase);
            const float bright = 0.5f + 0.5f * std::sin(u * 9.5f + s.seconds * 0.45f + phase * 1.3f);
            const float ripple = 0.75f + 0.25f * std::sin(u * 63 + s.seconds * 1.3f + phase);
            const float tall = a.h * (0.16f + 0.15f * bright), alpha = (0.10f + 0.42f * bright) * ripple;
            c.gradient({x, foot - tall, kStrip, tall}, kCurtains[(k + 1) % 3].with_alpha(0), kCurtains[k].with_alpha(alpha));
            c.gradient({x, foot, kStrip, 16}, kCurtains[k].with_alpha(alpha), kCurtains[k].with_alpha(0));
        }
    }
    hill(c, a, a.y + a.h * 0.80f + s.rise * 0.15f, a.h * 0.20f, 82, s.shift * 0.25f, 77, true, l.hills[1]);
    for (std::uint32_t row = 0; row < 2; ++row) { // two rows of firs
        const float base = a.y + a.h * (0.91f + 0.11f * static_cast<float>(row)) + s.rise * (0.3f + 0.15f * static_cast<float>(row)), gap = 25 + 15 * static_cast<float>(row), slide = s.shift * (0.5f + 0.3f * static_cast<float>(row));
        const int first = static_cast<int>(std::floor(slide / gap)) - 1;
        Path trees;
        for (int i = first; i < first + static_cast<int>(a.w / gap) + 4; ++i) {
            const auto n = static_cast<std::uint32_t>(i + 500) + row * 900;
            const float x = a.x + static_cast<float>(i) * gap - slide, tall = (46 + 50 * noise(n)) * (1 + 0.55f * static_cast<float>(row));
            const float sway = 1.6f * std::sin(s.seconds * 0.7f + static_cast<float>(i) * 0.6f);
            for (int tier = 0; tier < 3; ++tier) {
                const float t = static_cast<float>(tier), half = tall * (0.13f + 0.075f * t), top = base - tall * (1 - 0.25f * t);
                trees.add({{x + sway * (1 - t * 0.4f), top}, {x + half, top + tall * 0.42f}, {x - half, top + tall * 0.42f}});
            }
        }
        const Color dark = l.hills[2 + row];
        c.fill(trees, dark);
        const float ground = base - 38 - 28 * static_cast<float>(row);
        c.fill({a.x, ground, a.w, a.bottom() - ground + 1}, dark);
    }
}
void draw_city(Canvas& c, Rect a, const WallpaperState& s) {
    const auto [l, day, disc] = draw_sky(c, a, s);
    const float lit = 1 - clamp01(static_cast<float>(l.top.r + l.top.g + l.top.b) / 400 - 0.2f); // windows come on as the sky darkens
    for (std::uint32_t row = 0; row < 3; ++row) {
        const float r = static_cast<float>(row), wide = 46 + 18 * r, slide = s.shift * (0.2f + 0.25f * r), floor = a.y + a.h * (0.80f + 0.12f * r) + s.rise * (0.15f + 0.12f * r);
        const Color wall = l.hills[row + 1];
        const int first = static_cast<int>(std::floor(slide / wide)) - 1;
        for (int i = first; i < first + static_cast<int>(a.w / wide) + 4; ++i) {
            const auto n = static_cast<std::uint32_t>(i + 700) + row * 1300;
            const float x = a.x + static_cast<float>(i) * wide - slide, w = wide * (0.82f + 0.16f * noise(n + 9)), tall = a.h * (0.10f + 0.25f * noise(n)) * (1 - 0.12f * r);
            c.fill({x, floor - tall, w, a.bottom() - floor + tall + 1}, wall);
            if (noise(n + 3) > 0.72f) { // a mast with a slow light
                c.fill({x + w / 2, floor - tall - 26, 2, 26}, wall);
                c.fill({x + w / 2 - 1, floor - tall - 28, 4, 4}, rgb(0xff5a5a).with_alpha(0.35f + 0.65f * clamp01(std::sin(s.seconds * 1.6f + static_cast<float>(i)))));
            }
            const float pane = 5 + r, step = pane * 2.1f;
            std::uint32_t at = 0;
            for (float y = floor - tall + 9; y < a.bottom(); y += step * 1.25f)
                for (float u = x + 6; u + pane < x + w - 3; u += step, ++at) {
                    const float chance = noise(n * 131 + at);
                    if (chance > 0.45f) continue;
                    // each window has its own habit of going on and off
                    const float habit = std::sin(s.seconds * (0.05f + 0.1f * chance) + chance * 90);
                    if (habit > -0.75f) c.fill({u, y, pane, pane * 1.2f}, mix(rgb(0xffd58a), rgb(0xfff3d6), chance * 2).with_alpha(0.85f * lit));
                }
        }
        c.fill({a.x, a.y, a.w, a.h}, l.low.with_alpha(row < 2 ? 0.07f : 0)); // haze between rows
    }
    Path rain;
    for (std::uint32_t i = 0; i < 110; ++i) {
        const float near = noise(i + 11), fall = 420 + 420 * near, length = 9 + 15 * near;
        const float y = a.y - 30 + wrapped(noise(i + 211) * (a.h + 60) + s.seconds * fall, a.h + 60), x = a.x + wrapped(noise(i + 411) * a.w - (y - a.y) * 0.12f - s.shift * near, a.w);
        rain.stroke({{x, y}, {x - length * 0.12f, y + length}}, 0.7f + 0.7f * near);
    }
    c.fill(rain, mix(l.cloud, rgb(0xffffff), 0.4f).with_alpha(0.34f));
}
} // namespace
void draw_wallpaper(Canvas& canvas, Rect a, const WallpaperState& s) {
    Canvas c = canvas.clipped(a);
    switch (s.scene) {
    case Scene::picture: ui::draw_landscape(c, a); break;
    case Scene::hills: draw_hills(c, a, s); break;
    case Scene::sea: draw_sea(c, a, s); break;
    case Scene::lights: draw_lights(c, a, s); break;
    case Scene::city: draw_city(c, a, s); break;
    }
}
} // namespace parama::start
