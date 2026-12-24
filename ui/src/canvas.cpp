#include "parama/ui/canvas.hpp"
#include <numbers>
namespace parama::ui {
namespace {
std::uint32_t scale_pixel(std::uint32_t p, std::uint32_t k) { // k is 0..256
    const std::uint32_t rb = ((p & 0x00ff00ffu) * k >> 8) & 0x00ff00ffu;
    const std::uint32_t ag = ((p >> 8) & 0x00ff00ffu) * k & 0xff00ff00u;
    return rb | ag;
}
std::uint32_t premultiply(Color c, float coverage) {
    const float a = static_cast<float>(c.a) / 255.0f * coverage;
    auto part = [a](std::uint8_t v) { return static_cast<std::uint32_t>(static_cast<float>(v) * a + 0.5f); };
    return static_cast<std::uint32_t>(a * 255.0f + 0.5f) << 24 | part(c.r) << 16 | part(c.g) << 8 | part(c.b);
}
void over(std::uint32_t& below, std::uint32_t above) {
    const std::uint32_t a = above >> 24;
    if (a == 255) below = above;
    else if (above != 0) below = above + scale_pixel(below, 256 - a - (a >> 7));
}
// A see-through pixel over many: the same sum for each, with nothing to decide,
// so the compiler can do several at once.
void blend(std::uint32_t* out, int count, std::uint32_t above) {
    const std::uint32_t a = above >> 24, keep = 256 - a - (a >> 7);
    for (int x = 0; x < count; ++x) out[x] = above + scale_pixel(out[x], keep);
}
int down(float v) { return static_cast<int>(std::floor(v)); }
int up(float v) { return static_cast<int>(std::ceil(v)); }
} // namespace

void Path::circle(Vec2 centre, float radius) {
    const int steps = std::clamp(static_cast<int>(radius * 1.5f) + 12, 12, 160);
    std::vector<Vec2> loop;
    for (int i = 0; i < steps; ++i) {
        const float angle = 2 * std::numbers::pi_v<float> * static_cast<float>(i) / static_cast<float>(steps);
        loop.push_back({centre.x + radius * std::cos(angle), centre.y + radius * std::sin(angle)});
    }
    add(std::move(loop));
}
void Path::stroke(const std::vector<Vec2>& points, float width) {
    // Cut-square ends and pointed corners, as SVG draws by default. Neighbouring
    // pieces share their joint edge, so no part is covered twice.
    std::vector<Vec2> line;
    for (const Vec2 p : points)
        if (line.empty() || std::hypot(p.x - line.back().x, p.y - line.back().y) > 1e-3f) line.push_back(p);
    const bool closed = line.size() > 3 && std::hypot(line.front().x - line.back().x, line.front().y - line.back().y) <= 1e-3f;
    if (closed) line.pop_back();
    if (line.size() < 2) return;
    const float half = width / 2;
    const std::size_t count = closed ? line.size() : line.size() - 1;
    std::vector<Vec2> normal(count);
    for (std::size_t i = 0; i < count; ++i) {
        const Vec2 d = line[(i + 1) % line.size()] - line[i];
        normal[i] = Vec2{-d.y, d.x} * (half / std::hypot(d.x, d.y));
    }
    // Where two pieces meet: one shared offset, unless the turn is so sharp that
    // a point would reach far out. Then the joint is rounded instead.
    std::vector<bool> shared(line.size(), false);
    std::vector<Vec2> miter(line.size());
    for (std::size_t v = 0; v < line.size(); ++v) {
        if (!closed && (v == 0 || v + 1 == line.size())) continue;
        const Vec2 a = normal[(v + count - 1) % count], b = normal[v % count];
        const float cosine = (a.x * b.x + a.y * b.y) / (half * half);
        if (cosine > -0.5f) { shared[v] = true; miter[v] = (a + b) * (1 / (1 + cosine)); }
        else circle(line[v], half);
    }
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t j = (i + 1) % line.size();
        const Vec2 a = line[i], b = line[j], na = shared[i] ? miter[i] : normal[i], nb = shared[j] ? miter[j] : normal[i];
        add({a - na, b - nb, b + nb, a + na});
    }
}
void Surface::resize(int width, int height) {
    width_ = std::max(width, 0);
    height_ = std::max(height, 0);
    pixels_.assign(static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_), 0u);
}
Canvas::Canvas(Surface& target, float scale)
    : target_(&target), scale_(scale), left_(0), top_(0), right_(target.width()), bottom_(target.height()) {}
Canvas Canvas::clipped(Rect area) const {
    Canvas c = *this;
    const Vec2 a = to_pixels({area.x, area.y}), b = to_pixels({area.right(), area.bottom()});
    c.left_ = std::max(left_, static_cast<int>(std::lround(std::clamp(a.x, -1e6f, 1e6f))));
    c.top_ = std::max(top_, static_cast<int>(std::lround(std::clamp(a.y, -1e6f, 1e6f))));
    c.right_ = std::min(right_, static_cast<int>(std::lround(std::clamp(b.x, -1e6f, 1e6f))));
    c.bottom_ = std::min(bottom_, static_cast<int>(std::lround(std::clamp(b.y, -1e6f, 1e6f))));
    return c;
}
Canvas Canvas::moved(float dx, float dy) const {
    Canvas c = *this;
    c.origin_ = to_pixels({dx, dy});
    return c;
}
bool Canvas::visible(Rect area) const {
    const Vec2 a = to_pixels({area.x, area.y}), b = to_pixels({area.right(), area.bottom()});
    return b.x > static_cast<float>(left_) && b.y > static_cast<float>(top_)
        && a.x < static_cast<float>(right_) && a.y < static_cast<float>(bottom_);
}
void Canvas::fill(Rect area, Color color) {
    if (area.w <= 0 || area.h <= 0 || !visible(area)) return;
    const Vec2 a = to_pixels({area.x, area.y}), b = to_pixels({area.right(), area.bottom()});
    const float x0 = std::max(a.x, static_cast<float>(left_)), x1 = std::min(b.x, static_cast<float>(right_));
    const float y0 = std::max(a.y, static_cast<float>(top_)), y1 = std::min(b.y, static_cast<float>(bottom_));
    auto covered = [](int cell, float lo, float hi) { // how much of [cell, cell + 1] lies in [lo, hi]
        return clamp01(std::min(static_cast<float>(cell + 1), hi) - std::max(static_cast<float>(cell), lo));
    };
    const int first = down(x0), last = up(x1);
    for (int y = down(y0); y < up(y1); ++y) {
        const float cy = covered(y, y0, y1);
        const std::uint32_t whole = premultiply(color, cy);
        std::uint32_t* out = target_->row(y);
        int inner0 = first, inner1 = last;
        if (covered(first, x0, x1) < 1) { over(out[first], premultiply(color, cy * covered(first, x0, x1))); ++inner0; }
        if (inner1 > inner0 && covered(last - 1, x0, x1) < 1) { --inner1; over(out[inner1], premultiply(color, cy * covered(inner1, x0, x1))); }
        if (inner1 <= inner0) continue;
        if (whole >> 24 == 255) std::fill(out + inner0, out + inner1, whole);
        else if (whole >> 24 != 0) blend(out + inner0, inner1 - inner0, whole);
    }
}
void Canvas::outline(Rect r, float t, Color color) {
    fill({r.x, r.y, r.w, t}, color);
    fill({r.x, r.bottom() - t, r.w, t}, color);
    fill({r.x, r.y + t, t, r.h - 2 * t}, color);
    fill({r.right() - t, r.y + t, t, r.h - 2 * t}, color);
}
void Canvas::gradient(Rect area, Color from, Color to) {
    const Vec2 a = to_pixels({area.x, area.y}), b = to_pixels({area.right(), area.bottom()});
    const int x0 = std::max(left_, down(a.x)), x1 = std::min(right_, up(b.x));
    if (x1 <= x0 || b.y <= a.y) return;
    for (int y = std::max(top_, down(a.y)); y < std::min(bottom_, up(b.y)); ++y) {
        const std::uint32_t p = premultiply(mix(from, to, (static_cast<float>(y) + 0.5f - a.y) / (b.y - a.y)), 1);
        std::uint32_t* out = target_->row(y);
        if (p >> 24 == 255) std::fill(out + x0, out + x1, p);
        else for (int x = x0; x < x1; ++x) over(out[x], p);
    }
}
void Canvas::row_mask(int y, int x0, int count, const float* coverage, Color color) {
    std::uint32_t* out = target_->row(y) + x0;
    const std::uint32_t solid = premultiply(color, 1);
    float sum = 0;
    for (int x = 0; x < count;) {
        sum += coverage[x];
        // No edge crosses the pixels up to the next one that changes the sum, so
        // they are all covered alike and can be done as one run.
        int end = x + 1;
        while (end < count && coverage[end] == 0) ++end;
        const float c = std::min(std::fabs(sum), 1.0f);
        if (c > 0.002f) {
            const std::uint32_t p = c > 0.998f ? solid : scale_pixel(solid, static_cast<std::uint32_t>(c * 256));
            if (p >> 24 == 255) std::fill(out + x, out + end, p);
            else for (int i = x; i < end; ++i) over(out[i], p);
        }
        x = end;
    }
}
// Exact-area antialiasing: each edge adds its signed coverage to the pixels it
// crosses, and a running sum along each row gives the filled shape.
void Canvas::fill(const Path& path, Color color) {
    float min_x = 1e9f, min_y = 1e9f, max_x = -1e9f, max_y = -1e9f;
    for (const auto& loop : path.loops) for (Vec2 raw : loop) {
        const Vec2 p = to_pixels(raw);
        min_x = std::min(min_x, p.x); max_x = std::max(max_x, p.x);
        min_y = std::min(min_y, p.y); max_y = std::max(max_y, p.y);
    }
    const int x0 = std::max(left_, down(std::max(min_x, -1e6f))), x1 = std::min(right_, up(std::min(max_x, 1e6f)));
    const int y0 = std::max(top_, down(std::max(min_y, -1e6f))), y1 = std::min(bottom_, up(std::min(max_y, 1e6f)));
    if (x1 <= x0 || y1 <= y0) return;
    const int width = x1 - x0, height = y1 - y0, stride = width + 2;
    static thread_local std::vector<float> area;
    area.assign(static_cast<std::size_t>(stride) * static_cast<std::size_t>(height), 0.0f);
    const float limit = static_cast<float>(width);
    auto edge = [&](Vec2 p, Vec2 q) {
        if (p.y == q.y) return;
        const float sign = p.y < q.y ? 1.0f : -1.0f;
        if (p.y > q.y) std::swap(p, q);
        const float slope = (q.x - p.x) / (q.y - p.y);
        float x = p.x;
        if (p.y < 0) { x -= p.y * slope; p.y = 0; }
        for (int y = down(p.y); y < std::min(height, up(q.y)); ++y) {
            const float dy = std::min(static_cast<float>(y + 1), q.y) - std::max(static_cast<float>(y), p.y);
            const float next = x + slope * dy;
            const float d = dy * sign;
            const float a = std::clamp(std::min(x, next), 0.0f, limit), b = std::clamp(std::max(x, next), 0.0f, limit);
            float* row = area.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(stride);
            const int ia = down(a), ib = up(b);
            const float fa = static_cast<float>(ia);
            if (ib <= ia + 1) {
                const float middle = 0.5f * (a + b) - fa;
                row[ia] += d - d * middle;
                row[ia + 1] += d * middle;
            } else {
                const float s = 1 / (b - a), af = a - fa, bf = b - static_cast<float>(ib) + 1;
                const float start = 0.5f * s * (1 - af) * (1 - af), end = 0.5f * s * bf * bf;
                row[ia] += d * start;
                if (ib == ia + 2) row[ia + 1] += d * (1 - start - end);
                else {
                    const float second = s * (1.5f - af);
                    row[ia + 1] += d * (second - start);
                    for (int i = ia + 2; i < ib - 1; ++i) row[i] += d * s;
                    row[ib - 1] += d * (1 - (second + static_cast<float>(ib - ia - 3) * s) - end);
                }
                row[ib] += d * end;
            }
            x = next;
        }
    };
    const Vec2 corner{static_cast<float>(x0), static_cast<float>(y0)};
    for (const auto& loop : path.loops)
        for (std::size_t i = 0; i < loop.size(); ++i)
            edge(to_pixels(loop[i]) - corner, to_pixels(loop[(i + 1) % loop.size()]) - corner);
    for (int y = 0; y < height; ++y)
        row_mask(y0 + y, x0, width, area.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(stride), color);
}
void Canvas::mask(int px, int py, int width, int height, const std::uint8_t* alpha, Color color) {
    const std::uint32_t solid = premultiply(color, 1);
    for (int y = std::max(py, top_); y < std::min(py + height, bottom_); ++y) {
        const std::uint8_t* in = alpha + static_cast<std::size_t>(y - py) * static_cast<std::size_t>(width);
        std::uint32_t* out = target_->row(y);
        for (int x = std::max(px, left_); x < std::min(px + width, right_); ++x) {
            const std::uint32_t c = in[x - px];
            if (c == 255) over(out[x], solid);
            else if (c != 0) over(out[x], scale_pixel(solid, c + (c >> 7)));
        }
    }
}
void Canvas::image(const Surface& source, Vec2 at, float opacity) {
    const Vec2 p = to_pixels(at);
    const int px = static_cast<int>(std::lround(p.x)), py = static_cast<int>(std::lround(p.y));
    const auto k = static_cast<std::uint32_t>(clamp01(opacity) * 256);
    const int x0 = std::max(px, left_), x1 = std::min(px + source.width(), right_);
    if (k == 0 || x1 <= x0) return;
    for (int y = std::max(py, top_); y < std::min(py + source.height(), bottom_); ++y) {
        const std::uint32_t* in = source.row(y - py) - px;
        std::uint32_t* out = target_->row(y);
        // Most pictures are solid from end to end, and such a row is copied, or
        // faded, with nothing to decide pixel by pixel.
        std::uint32_t all = 0xff000000u;
        for (int x = x0; x < x1; ++x) all &= in[x];
        const bool solid = all >> 24 == 255;
        if (k == 256) {
            if (solid) std::copy(in + x0, in + x1, out + x0);
            else for (int x = x0; x < x1; ++x) over(out[x], in[x]);
        } else if (solid) {
            const std::uint32_t a = (255 * k) >> 8, keep = 256 - a - (a >> 7);
            for (int x = x0; x < x1; ++x) out[x] = scale_pixel(in[x], k) + scale_pixel(out[x], keep);
        } else for (int x = x0; x < x1; ++x) over(out[x], scale_pixel(in[x], k));
    }
}
void Canvas::stretch(const Surface& source, Rect area) {
    if (source.width() <= 0 || source.height() <= 0) return;
    const Vec2 a = to_pixels({area.x, area.y}), b = to_pixels({area.x + area.w, area.y + area.h});
    const float w = b.x - a.x, h = b.y - a.y;
    constexpr float most = 1e8f; // past this, or not a number, is nonsense
    if (!(w > 0.5f && h > 0.5f && w < most && h < most && std::fabs(a.x) < most && std::fabs(a.y) < most)) return;
    const int x0 = std::max(left_, down(a.x + 0.5f)), x1 = std::min(right_, down(b.x + 0.5f));
    const int y0 = std::max(top_, down(a.y + 0.5f)), y1 = std::min(bottom_, down(b.y + 0.5f));
    if (x1 <= x0 || y1 <= y0) return;
    // Which two source lines a target line mixes, and how much of the second.
    struct Take { int at, next; std::uint32_t part; };
    const auto take = [](int pixel, float from, float size, int count) {
        const float s = std::clamp((static_cast<float>(pixel) + 0.5f - from) / size * static_cast<float>(count) - 0.5f, 0.0f, static_cast<float>(count - 1));
        const int i = static_cast<int>(s);
        return Take{i, std::min(i + 1, count - 1), static_cast<std::uint32_t>((s - static_cast<float>(i)) * 256)};
    };
    const auto mix_pixels = [](std::uint32_t p, std::uint32_t q, std::uint32_t part) {
        return p == q ? p : scale_pixel(p, 256 - part) + scale_pixel(q, part);
    };
    std::vector<Take> across; // the same for every line, so worked out once
    across.reserve(static_cast<std::size_t>(x1 - x0));
    for (int x = x0; x < x1; ++x) across.push_back(take(x, a.x, w, source.width()));
    std::vector<std::uint32_t> line(static_cast<std::size_t>(source.width()));
    for (int y = y0; y < y1; ++y) {
        const Take v = take(y, a.y, h, source.height());
        const std::uint32_t* upper = source.row(v.at);
        const std::uint32_t* lower = source.row(v.next);
        for (int i = across.front().at; i <= across.back().next; ++i)
            line[static_cast<std::size_t>(i)] = mix_pixels(upper[i], lower[i], v.part);
        std::uint32_t* out = target_->row(y) + x0;
        for (const Take& t : across) {
            std::uint32_t p = mix_pixels(line[static_cast<std::size_t>(t.at)], line[static_cast<std::size_t>(t.next)], t.part);
            if (p >> 24 >= 252) p |= 0xff000000u; // rounding leaves 254 of 255 in solid pictures
            over(*out++, p);
        }
    }
}
void Canvas::project(const Surface& source, const Quad& corners, float opacity, float brightness) {
    if (source.width() <= 0 || source.height() <= 0) return;
    Quad q;
    for (std::size_t i = 0; i < 4; ++i) q[i] = to_pixels(corners[i]);
    // Homography from the unit square to the quad (Heckbert), then its inverse.
    const Vec2 d1 = q[1] - q[2], d2 = q[3] - q[2], sum = q[0] - q[1] + q[2] - q[3];
    const float det = d1.x * d2.y - d2.x * d1.y;
    if (std::fabs(det) < 1e-3f) return; // edge-on
    const float g = (sum.x * d2.y - d2.x * sum.y) / det, h = (d1.x * sum.y - sum.x * d1.y) / det;
    const float a = q[1].x - q[0].x + g * q[1].x, b = q[3].x - q[0].x + h * q[3].x, c = q[0].x;
    const float d = q[1].y - q[0].y + g * q[1].y, e = q[3].y - q[0].y + h * q[3].y, f = q[0].y;
    const float A = e - f * h, B = c * h - b, C = b * f - c * e;
    const float D = f * g - d, E = a - c * g, F = c * d - a * f;
    const float G = d * h - e * g, H = b * g - a * h, I = a * e - b * d;
    float min_x = q[0].x, max_x = q[0].x, min_y = q[0].y, max_y = q[0].y;
    for (Vec2 p : q) {
        min_x = std::min(min_x, p.x); max_x = std::max(max_x, p.x);
        min_y = std::min(min_y, p.y); max_y = std::max(max_y, p.y);
    }
    if (!(max_x - min_x < 1e5f) || !(max_y - min_y < 1e5f)) return;
    const float sw = static_cast<float>(source.width()), sh = static_cast<float>(source.height());
    const int mx = source.width() - 1, my = source.height() - 1;
    const auto dim = static_cast<std::uint32_t>(clamp01(brightness) * 256), fade = static_cast<std::uint32_t>(clamp01(opacity) * 256);
    // How far u and v move over one pixel, at most: twice what they do at the
    // corners. A pixel further inside than that needs no edge smoothing.
    float near_u = 0, near_v = 0;
    constexpr float corner_u[] = {0, 1, 1, 0}, corner_v[] = {0, 0, 1, 1};
    for (std::size_t i = 0; i < 4; ++i) {
        const float inv = 2 / std::max(std::fabs(G * q[i].x + H * q[i].y + I), 1e-9f);
        near_u = std::max(near_u, std::hypot(A - corner_u[i] * G, B - corner_u[i] * H) * inv);
        near_v = std::max(near_v, std::hypot(D - corner_v[i] * G, E - corner_v[i] * H) * inv);
    }
    for (int y = std::max(top_, down(min_y)); y < std::min(bottom_, up(max_y)); ++y) {
        std::uint32_t* out = target_->row(y);
        const float py = static_cast<float>(y) + 0.5f;
        for (int x = std::max(left_, down(min_x)); x < std::min(right_, up(max_x)); ++x) {
            const float px = static_cast<float>(x) + 0.5f;
            const float w = G * px + H * py + I;
            if (std::fabs(w) < 1e-9f) continue;
            const float inv = 1 / w;
            const float nu = A * px + B * py + C, nv = D * px + E * py + F;
            const float u = nu * inv, v = nv * inv;
            // Distance to each edge in destination pixels gives smooth borders.
            float edge = 1;
            if (!(u > near_u && u < 1 - near_u && v > near_v && v < 1 - near_v)) {
                const float du = std::hypot(A - u * G, B - u * H) * std::fabs(inv), dv = std::hypot(D - v * G, E - v * H) * std::fabs(inv);
                edge = std::min({u / du, (1 - u) / du, v / dv, (1 - v) / dv}) + 0.5f;
                if (!(edge > 0)) continue;
            }
            const float sx = std::clamp(u * sw - 0.5f, 0.0f, sw - 1), sy = std::clamp(v * sh - 0.5f, 0.0f, sh - 1);
            const int ix = static_cast<int>(sx), iy = static_cast<int>(sy);
            const auto fx = static_cast<std::uint32_t>((sx - static_cast<float>(ix)) * 256), fy = static_cast<std::uint32_t>((sy - static_cast<float>(iy)) * 256);
            const std::uint32_t* r0 = source.row(iy);
            const std::uint32_t* r1 = source.row(std::min(iy + 1, my));
            const int jx = std::min(ix + 1, mx);
            std::uint32_t p = r0[ix];
            // Most of a tile is one flat colour, with nothing to mix.
            if (((p ^ r0[jx]) | (p ^ r1[ix]) | (p ^ r1[jx])) != 0) {
                const std::uint32_t t = scale_pixel(p, 256 - fx) + scale_pixel(r0[jx], fx);
                const std::uint32_t s = scale_pixel(r1[ix], 256 - fx) + scale_pixel(r1[jx], fx);
                p = scale_pixel(t, 256 - fy) + scale_pixel(s, fy);
            }
            if (dim < 256) p = (p & 0xff000000u) | (scale_pixel(p, dim) & 0x00ffffffu);
            if (edge < 1) p = scale_pixel(p, static_cast<std::uint32_t>(edge * 256));
            if (fade < 256) p = scale_pixel(p, fade);
            // Rounding above can leave 254 of 255 inside solid pictures.
            if (p >> 24 >= 252 && edge >= 1 && fade == 256) p |= 0xff000000u;
            over(out[x], p);
        }
    }
}
} // namespace parama::ui
