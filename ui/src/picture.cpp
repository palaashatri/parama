#include "parama/ui/picture.hpp"
#include "parama/ui/path.hpp"
namespace parama::ui {
namespace {
struct Ridge { const char* d; std::uint32_t color; };
struct Art {
    float w, h;
    std::uint32_t sky;
    float sun_x, sun_y, sun_r;
    std::uint32_t sun;
    Ridge ridges[4];
};
// Three shapes of hill, used by the photographs in several lights.
#define PEAKS "M0 96l52-34 40 24 58-46 62 50 44-22 60 34 46-20v94H0z"
#define SHARP "M0 70l90 30 70-50 90 44 112-40v122H0z"
#define SOFT "M0 110c60-50 110-10 180-30s120-30 182 6v90H0z"
#define SAW "M0 60l60 40 80-70 70 80 60-40 92 50v56H0z"
#define MIDDLE "M0 128l70-30 64 26 76-34 72 34 80-24v76H0z"
#define FRONT "M0 152c70-18 120 6 186-4s110-12 176 4v24H0z"
#define PHOTO(sky, x, y, sun, far, c1, c2, c3) {362, 176, sky, x, y, 28, sun, {{far, c1}, {MIDDLE, c2}, {FRONT, c3}, {"", 0}}}
constexpr Art kPhotographs[kPictures] = {
    PHOTO(0xf3b27a, 262, 70, 0xfff1d6, PEAKS, 0xc46a5a, 0x6f3f63, 0x2b1c3d),
    PHOTO(0xf7c9c4, 80, 52, 0xfff3ee, SHARP, 0xd98a8a, 0x9c5468, 0x4a2338),
    PHOTO(0xbfe0ea, 180, 60, 0xffffff, SOFT, 0x6fa9bd, 0x2f6d86, 0x123c50),
    PHOTO(0xf6e3a8, 300, 50, 0xfffbe8, SAW, 0xb9b45a, 0x6c8a3a, 0x2f4a22),
    PHOTO(0x1d2350, 80, 52, 0xf4efd6, SHARP, 0x2f3a78, 0x171c42, 0x0a0c20),
    PHOTO(0xdfe6f2, 300, 50, 0xffffff, SAW, 0xb7c4dc, 0x7f90b5, 0x3b4a70),
    PHOTO(0xbfe0ea, 262, 70, 0xffffff, PEAKS, 0x6fa9bd, 0x2f6d86, 0x123c50),
    PHOTO(0xf3b27a, 180, 60, 0xfff1d6, SOFT, 0xc46a5a, 0x6f3f63, 0x2b1c3d),
    PHOTO(0xf6e3a8, 180, 60, 0xfffbe8, SOFT, 0xb9b45a, 0x6c8a3a, 0x2f4a22),
};
constexpr Art kTall = {390, 844, 0xefa877, 286, 318, 62, 0xfff1d6,
    {{"M0 430l70-70 58 44 84-96 78 92 44-34 56 50v440H0z", 0xb85d55}, {"M0 510l96-62 76 52 92-74 70 60 56-30v400H0z", 0x74405f},
     {"M0 600c90-44 150 10 226-14s110-40 164-12v270H0z", 0x3b2447}, {"M0 690c110-30 200 16 390-10v164H0z", 0x1c1128}}};
constexpr Art kWide = {1440, 900, 0xefa877, 1130, 250, 92, 0xfff1d6,
    {{"M0 470l190-150 150 92 220-190 230 200 160-84 220 130 270-110v542H0z", 0xb85d55}, {"M0 590l270-110 240 96 290-126 270 126 370-90v414H0z", 0x74405f},
     {"M0 700c280-70 460 24 740-16s440-46 700 16v200H0z", 0x3b2447}, {"", 0}}};
// Scaled to cover the area, centred, like SVG's "slice".
void draw(Canvas& canvas, Rect area, const Art& art) {
    if (area.w <= 0 || area.h <= 0 || !canvas.visible(area)) return;
    Canvas c = canvas.clipped(area);
    c.fill(area, rgb(art.sky));
    const float k = std::max(area.w / art.w, area.h / art.h);
    const Vec2 origin{area.x + (area.w - art.w * k) / 2, area.y + (area.h - art.h * k) / 2};
    Path sun;
    sun.circle(origin + Vec2{art.sun_x, art.sun_y} * k, art.sun_r * k);
    c.fill(sun, rgb(art.sun));
    for (const Ridge& ridge : art.ridges) {
        Path path;
        for (Outline& o : outline(ridge.d)) {
            for (Vec2& p : o.points) p = origin + p * k;
            // The shapes end exactly on the picture's edge; reach past it so no
            // line of sky shows there after rounding.
            for (Vec2& p : o.points) {
                if (p.y >= origin.y + art.h * k - 0.5f) p.y += 2;
                if (p.x <= origin.x + 0.5f) p.x -= 2;
                if (p.x >= origin.x + art.w * k - 0.5f) p.x += 2;
            }
            path.add(std::move(o.points));
        }
        if (!path.loops.empty()) c.fill(path, rgb(ridge.color));
    }
}
} // namespace
void draw_picture(Canvas& canvas, Rect area, int variant) {
    draw(canvas, area, kPhotographs[((variant % kPictures) + kPictures) % kPictures]);
}
void draw_landscape(Canvas& canvas, Rect area) { draw(canvas, area, area.w > area.h ? kWide : kTall); }
} // namespace parama::ui
