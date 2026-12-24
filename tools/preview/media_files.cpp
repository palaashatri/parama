#include "media_files.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
namespace preview {
namespace {
void put(std::vector<std::uint8_t>& out, std::uint32_t value, int bytes) {
    for (int i = 0; i < bytes; ++i) out.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
}
void tag(std::vector<std::uint8_t>& out, const char* text) { out.insert(out.end(), text, text + std::strlen(text)); }
} // namespace
std::vector<std::uint8_t> wav(int rate, int channels, std::span<const std::int16_t> samples) {
    std::vector<std::uint8_t> out;
    const auto data = static_cast<std::uint32_t>(samples.size() * 2);
    tag(out, "RIFF"); put(out, 36 + data, 4); tag(out, "WAVEfmt ");
    put(out, 16, 4); put(out, 1, 2); put(out, static_cast<std::uint32_t>(channels), 2); put(out, static_cast<std::uint32_t>(rate), 4);
    put(out, static_cast<std::uint32_t>(rate * channels * 2), 4); put(out, static_cast<std::uint32_t>(channels * 2), 2); put(out, 16, 2);
    tag(out, "data"); put(out, data, 4);
    for (const std::int16_t s : samples) put(out, static_cast<std::uint16_t>(s), 2);
    return out;
}
std::vector<std::uint8_t> y4m(int width, int height, int rate, int frames, int scene) {
    std::vector<std::uint8_t> out;
    char head[64];
    std::snprintf(head, sizeof head, "YUV4MPEG2 W%d H%d F%d:1 Ip A1:1 C420jpeg\n", width, height, rate);
    tag(out, head);
    for (int n = 0; n < frames; ++n) {
        tag(out, "FRAME\n");
        const float t = static_cast<float>(n) / static_cast<float>(std::max(1, rate));
        const float sun_x = static_cast<float>(width) * (0.2f + 0.12f * t), sun_y = static_cast<float>(height) * (0.55f - 0.07f * t);
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x) {
                const float fx = static_cast<float>(x), fy = static_cast<float>(y);
                const float sea = static_cast<float>(height) * (scene == 1 ? 0.5f : 0.68f) +
                                  (scene == 1 ? 5.0f : 2.0f) * std::sin(fx * 0.09f + t * (scene == 1 ? 3.0f : 1.2f) + fy * 0.3f);
                int v = static_cast<int>(70 + 110 * fy / static_cast<float>(height));
                if (std::hypot(fx - sun_x, fy - sun_y) < static_cast<float>(height) * 0.11f) v = 225;
                if (fy > sea) v = static_cast<int>(60 + 25 * std::sin(fx * 0.2f - t * 2 + fy * 0.5f));
                out.push_back(static_cast<std::uint8_t>(std::clamp(v, 16, 235)));
            }
        for (int plane = 0; plane < 2; ++plane)
            for (int y = 0; y < height / 2; ++y)
                for (int x = 0; x < width / 2; ++x) {
                    const bool water = static_cast<float>(2 * y) > static_cast<float>(height) * (scene == 1 ? 0.5f : 0.68f);
                    const int u = water ? 160 : 118, v = water ? 110 : 150 + (scene == 2 ? 30 : 0);
                    out.push_back(static_cast<std::uint8_t>(plane == 0 ? u : v));
                }
    }
    return out;
}
std::vector<std::uint8_t> tune(int which) {
    // Notes as semitones above A3; -100 is a rest. Three tunes written for PARAMA.
    static constexpr int kTunes[3][16] = {
        {3, 7, 10, 15, 12, 10, 7, -100, 5, 8, 12, 17, 15, 12, 10, 3},
        {0, 0, 7, 7, 9, 9, 5, -100, 4, 2, 4, 7, 2, -100, 0, 0},
        {12, 10, 7, 3, 5, 7, 10, -100, 12, 15, 12, 10, 7, 5, 3, 0},
    };
    constexpr int kRate = 22050;
    const int n = std::clamp(which, 0, 2);
    const float beat = n == 1 ? 0.42f : n == 2 ? 0.3f : 0.36f;
    std::vector<std::int16_t> samples;
    for (int bar = 0; bar < 2; ++bar)
        for (const int note : kTunes[n]) {
            const float pitch = note <= -100 ? 0 : 220.0f * std::pow(2.0f, static_cast<float>(note) / 12);
            const int length = static_cast<int>(beat * kRate);
            for (int i = 0; i < length; ++i) {
                const float t = static_cast<float>(i) / kRate, fade = std::min(1.0f, t * 40) * std::exp(-t * 4.0f);
                const float wave = std::sin(6.2831853f * pitch * t) + 0.3f * std::sin(12.566371f * pitch * t) + 0.12f * std::sin(18.849556f * pitch * t);
                samples.push_back(static_cast<std::int16_t>(wave * fade * 14000));
            }
        }
    return wav(kRate, 1, samples);
}
} // namespace preview
