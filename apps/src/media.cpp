#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string_view>
#include "parama/apps/media.hpp"
namespace parama::apps {
namespace {
std::uint32_t little(std::span<const std::uint8_t> b, std::size_t at, int bytes) {
    std::uint32_t value = 0;
    for (int i = bytes - 1; i >= 0; --i) value = value << 8 | b[at + static_cast<std::size_t>(i)];
    return value;
}
bool is(std::span<const std::uint8_t> b, std::size_t at, const char* text) {
    const std::size_t n = std::strlen(text);
    return at <= b.size() && b.size() - at >= n && std::memcmp(b.data() + at, text, n) == 0;
}
// A whole number with nothing else in it, no larger than most. -1 otherwise.
long number(std::string_view text, long most) {
    long value = 0;
    if (text.empty()) return -1;
    for (const char c : text) {
        if (c < '0' || c > '9') return -1;
        value = value * 10 + (c - '0');
        if (value > most) return -1;
    }
    return value;
}
} // namespace

std::optional<Sound> read_wav(std::span<const std::uint8_t> b) {
    if (b.size() > kMaxSoundBytes || !is(b, 0, "RIFF") || !is(b, 8, "WAVE")) return {};
    Sound sound;
    std::size_t at = 12;
    while (b.size() - at >= 8) {
        const std::size_t body = at + 8, left = b.size() - body;
        std::size_t length = little(b, at + 4, 4);
        const bool data = is(b, at, "data");
        if (length > left) {
            if (!data) return {};
            length = left; // cut short: keep what is there
        }
        if (is(b, at, "fmt ")) {
            if (length < 16 || little(b, body, 2) != 1 || little(b, body + 14, 2) != 16) return {};
            const std::uint32_t channels = little(b, body + 2, 2), rate = little(b, body + 4, 4);
            if (channels < 1 || channels > 2 || rate < 8000 || rate > 48000) return {};
            sound.channels = static_cast<int>(channels);
            sound.rate = static_cast<int>(rate);
        } else if (data) {
            if (sound.channels == 0) return {};
            const std::size_t frames = length / (2 * static_cast<std::size_t>(sound.channels));
            sound.samples.resize(frames * static_cast<std::size_t>(sound.channels));
            for (std::size_t i = 0; i < sound.samples.size(); ++i) sound.samples[i] = static_cast<std::int16_t>(little(b, body + 2 * i, 2));
            if (frames == 0) return {};
            return sound;
        }
        at = body + std::min(left, length + (length & 1));
    }
    return {};
}

std::optional<Movie> read_y4m(std::span<const std::uint8_t> b) {
    if (b.size() > kMaxMovieBytes || !is(b, 0, "YUV4MPEG2 ")) return {};
    const std::string_view all(reinterpret_cast<const char*>(b.data()), b.size());
    const std::size_t end = all.substr(0, 256).find('\n');
    if (end == std::string_view::npos) return {};
    Movie movie;
    std::string_view head = all.substr(10, end - 10);
    while (!head.empty()) {
        const std::size_t space = head.find(' ');
        const std::string_view word = head.substr(0, space);
        head = space == std::string_view::npos ? std::string_view() : head.substr(space + 1);
        if (word.empty()) continue;
        const std::string_view value = word.substr(1);
        if (word[0] == 'W') movie.width = static_cast<int>(number(value, kMaxMovieSide));
        else if (word[0] == 'H') movie.height = static_cast<int>(number(value, kMaxMovieSide));
        else if (word[0] == 'C' && !value.starts_with("420")) return {};
        else if (word[0] == 'F') {
            const std::size_t colon = value.find(':');
            if (colon == std::string_view::npos) return {};
            const long above = number(value.substr(0, colon), 1000000), below = number(value.substr(colon + 1), 1000000);
            if (above <= 0 || below <= 0) return {};
            movie.rate = static_cast<float>(above) / static_cast<float>(below);
        }
    }
    if (movie.width < 2 || movie.height < 2 || movie.width % 2 || movie.height % 2 || !(movie.rate >= 1 && movie.rate <= 120)) return {};
    const std::size_t size = static_cast<std::size_t>(movie.width) * static_cast<std::size_t>(movie.height) * 3 / 2;
    std::size_t at = end + 1;
    while (movie.frames.size() < kMaxMovieFrames && is(b, at, "FRAME")) {
        const std::size_t line = all.substr(at, 80).find('\n');
        if (line == std::string_view::npos || b.size() - at - line - 1 < size) break;
        at += line + 1;
        movie.frames.emplace_back(b.begin() + static_cast<std::ptrdiff_t>(at), b.begin() + static_cast<std::ptrdiff_t>(at + size));
        at += size;
    }
    if (movie.frames.empty()) return {};
    return movie;
}

void Movie::draw(std::size_t frame, ui::Surface& into) const {
    if (frames.empty()) return;
    const std::vector<std::uint8_t>& f = frames[std::min(frame, frames.size() - 1)];
    if (into.width() != width || into.height() != height) into.resize(width, height);
    const std::size_t w = static_cast<std::size_t>(width), h = static_cast<std::size_t>(height);
    const std::uint8_t* u = f.data() + w * h;
    const std::uint8_t* v = u + w / 2 * (h / 2);
    const auto byte = [](int value) { return static_cast<std::uint32_t>(std::clamp(value >> 8, 0, 255)); };
    for (std::size_t y = 0; y < h; ++y) {
        std::uint32_t* row = into.row(static_cast<int>(y));
        for (std::size_t x = 0; x < w; ++x) {
            const std::size_t c = y / 2 * (w / 2) + x / 2;
            const int light = 298 * (f[y * w + x] - 16) + 128, blue = u[c] - 128, red = v[c] - 128;
            row[x] = 0xff000000u | byte(light + 409 * red) << 16 | byte(light - 100 * blue - 208 * red) << 8 | byte(light + 516 * blue);
        }
    }
}

void draw_surface(ui::Frame& f, const ui::Surface& s, ui::Rect area) {
    ui::Canvas* canvas = f.canvas();
    if (!canvas || s.width() <= 0 || s.height() <= 0 || area.w <= 0 || area.h <= 0) return;
    const float k = std::min(area.w / static_cast<float>(s.width()), area.h / static_cast<float>(s.height()));
    const float w = static_cast<float>(s.width()) * k, h = static_cast<float>(s.height()) * k;
    const ui::Rect r{area.centre().x - w / 2, area.centre().y - h / 2, w, h};
    canvas->project(s, {{{r.x, r.y}, {r.right(), r.y}, {r.right(), r.bottom()}, {r.x, r.bottom()}}});
}
std::string minutes(float seconds) {
    const int all = static_cast<int>(std::max(0.0f, seconds) + 0.01f);
    char text[16];
    std::snprintf(text, sizeof text, "%d:%02d", all / 60, all % 60);
    return text;
}
} // namespace parama::apps
