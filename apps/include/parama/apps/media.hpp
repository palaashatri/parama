// Music and Videos, and the two plain file formats they play: WAV with 16-bit
// samples and YUV4MPEG2 with 4:2:0 frames. Files come from outside, so both
// readers check every length and keep within fixed limits.
#pragma once
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>
#include "parama/apps/services.hpp"
#include "parama/ui/page.hpp"
namespace parama::apps {
struct Sound {
    int rate = 0, channels = 0;
    std::vector<std::int16_t> samples; // interleaved
    std::size_t frames() const { return channels > 0 ? samples.size() / static_cast<std::size_t>(channels) : 0; }
    float seconds() const { return rate > 0 ? static_cast<float>(frames()) / static_cast<float>(rate) : 0; }
};
inline constexpr std::size_t kMaxSoundBytes = 64u << 20, kMaxMovieBytes = 128u << 20, kMaxMovieFrames = 3600;
inline constexpr int kMaxMovieSide = 640;
std::optional<Sound> read_wav(std::span<const std::uint8_t> bytes);
struct Movie {
    int width = 0, height = 0;
    float rate = 0; // frames a second
    std::vector<std::vector<std::uint8_t>> frames; // the Y plane, then U, then V
    float seconds() const { return rate > 0 ? static_cast<float>(frames.size()) / rate : 0; }
    void draw(std::size_t frame, ui::Surface& into) const; // resizes it to the movie
};
std::optional<Movie> read_y4m(std::span<const std::uint8_t> bytes);

class Music : public ui::Page {
public:
    static constexpr std::size_t kMaxTracks = 500, kAhead = Speaker::kRate / 5;
    explicit Music(Speaker* speaker) : speaker_(speaker) {}
    bool add(std::string title, std::string artist, std::span<const std::uint8_t> wav);
    void play(std::size_t track);
    void pause();
    void resume();
    void skip(int step);      // to the next or the one before
    void seek(float seconds);
    bool playing() const { return playing_; }
    std::size_t current() const { return current_; }
    std::size_t count() const { return tracks_.size(); }
    float position() const;   // seconds of the current track that have been heard
    void tick(float seconds) override;
    float next_change() const override;
    void crashed() override;
    bool back() override;
    bool card(ui::Frame& f, ui::Rect area) override;
    ui::Vec2 window_size() const override { return {390, 560}; }
    std::vector<std::string> contents() const override;
    void show(std::string_view name) override;
protected:
    void build(ui::Frame& f, ui::Rect area) override;
private:
    struct Track { std::string title, artist; Sound sound; };
    void feed();
    void list(ui::Frame& f, ui::Rect area);
    void now_playing(ui::Frame& f, ui::Rect area);
    Speaker* speaker_;
    std::vector<Track> tracks_;
    std::size_t current_ = 0;
    double sent_ = 0; // frames of the current track handed to the speaker, at its own rate
    bool playing_ = false, started_ = false;
};

class Videos : public ui::Page {
public:
    static constexpr std::size_t kMaxClips = 100;
    bool add(std::string title, std::span<const std::uint8_t> y4m);
    void watch(std::size_t clip);
    bool playing() const { return playing_; }
    int watching() const { return watching_; } // -1 in the list
    std::size_t frame() const;
    std::size_t count() const { return clips_.size(); }
    void tick(float seconds) override;
    float next_change() const override;
    void crashed() override;
    bool back() override;
    bool card(ui::Frame& f, ui::Rect area) override;
    ui::Vec2 window_size() const override { return {480, 440}; }
    std::vector<std::string> contents() const override;
    void show(std::string_view name) override;
protected:
    void build(ui::Frame& f, ui::Rect area) override;
private:
    struct Clip { std::string title; Movie movie; ui::Surface thumbnail; };
    std::vector<std::unique_ptr<Clip>> clips_;
    ui::Surface picture_;
    int watching_ = -1;
    float at_ = 0, unseen_ = 0;
    bool playing_ = false;
};
// A surface drawn as large as fits in an area, keeping its shape.
void draw_surface(ui::Frame& f, const ui::Surface& surface, ui::Rect area);
std::string minutes(float seconds); // 1:05
} // namespace parama::apps
