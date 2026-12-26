// Writes the two media formats, and makes the sample tunes and clips. All of it
// is made here by arithmetic: there is no outside music or film.
#pragma once
#include <cstdint>
#include <span>
#include <vector>
namespace preview {
std::vector<std::uint8_t> wav(int rate, int channels, std::span<const std::int16_t> samples);
// A plain moving scene, for tests and for the sample clips.
std::vector<std::uint8_t> y4m(int width, int height, int rate, int frames, int scene = 0);
// A short tune of our own; 0 to 2.
std::vector<std::uint8_t> tune(int which);
} // namespace preview
