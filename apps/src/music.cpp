#include <algorithm>
#include <cmath>
#include "parama/apps/media.hpp"
namespace parama::apps {
using namespace ui;
namespace {
constexpr Color kWhite = rgb(0xffffff), kGrey = rgb(0xa9a9b2), kLine = rgb(0x3A3A42);
}
bool Music::add(std::string title, std::string artist, std::span<const std::uint8_t> wav) {
    if (tracks_.size() >= kMaxTracks) return false;
    auto sound = read_wav(wav);
    if (!sound) return false;
    if (title.size() > 60) title.resize(60);
    if (artist.size() > 60) artist.resize(60);
    tracks_.push_back({std::move(title), std::move(artist), std::move(*sound)});
    return true;
}
void Music::play(std::size_t track) {
    if (!speaker_ || track >= tracks_.size()) return;
    speaker_->clear();
    if (track != current_ || !started_ || sent_ >= static_cast<double>(tracks_[track].sound.frames())) sent_ = 0;
    current_ = track;
    started_ = playing_ = true;
    device().sounding = true;
    feed();
}
void Music::pause() {
    if (!playing_) return;
    sent_ = static_cast<double>(position()) * tracks_[current_].sound.rate;
    speaker_->clear(); // what was not heard is taken back
    playing_ = false;
    device().sounding = false;
}
void Music::resume() {
    if (tracks_.empty()) return;
    play(current_);
}
void Music::skip(int step) {
    if (tracks_.empty()) return;
    const int count = static_cast<int>(tracks_.size());
    current_ = static_cast<std::size_t>(((static_cast<int>(current_) + step) % count + count) % count);
    sent_ = 0;
    if (speaker_) speaker_->clear();
    if (playing_) feed();
}
void Music::seek(float seconds) {
    if (tracks_.empty()) return;
    const Sound& sound = tracks_[current_].sound;
    sent_ = static_cast<double>(std::clamp(seconds, 0.0f, sound.seconds())) * sound.rate;
    started_ = true;
    if (speaker_) speaker_->clear();
    if (playing_) feed();
}
float Music::position() const {
    if (tracks_.empty()) return 0;
    const Sound& sound = tracks_[current_].sound;
    const double waiting = speaker_ ? static_cast<double>(speaker_->queued()) * sound.rate / Speaker::kRate : 0;
    return static_cast<float>(std::max(0.0, std::min(sent_, static_cast<double>(sound.frames())) - waiting) / sound.rate);
}
// Keeps a fifth of a second ready, at the speaker's rate and the chosen volume.
void Music::feed() {
    if (!playing_ || !speaker_) return;
    const int gain = std::clamp(device().media_volume, 0, 15);
    std::int16_t part[2048];
    while (speaker_->queued() < kAhead) {
        const Sound& sound = tracks_[current_].sound;
        const std::size_t frames = sound.frames(), channels = static_cast<std::size_t>(sound.channels);
        const double step = static_cast<double>(sound.rate) / Speaker::kRate;
        std::size_t made = 0;
        for (; made < 1024 && sent_ < static_cast<double>(frames); ++made, sent_ += step) {
            const std::size_t at = static_cast<std::size_t>(sent_), after = std::min(at + 1, frames - 1);
            const float along = static_cast<float>(sent_ - static_cast<double>(at));
            for (std::size_t side = 0; side < 2; ++side) {
                const std::size_t channel = std::min(side, channels - 1);
                const float value = mix(static_cast<float>(sound.samples[at * channels + channel]), static_cast<float>(sound.samples[after * channels + channel]), along);
                part[2 * made + side] = static_cast<std::int16_t>(static_cast<int>(value) * gain / 15);
            }
        }
        if (made > 0) speaker_->queue({part, 2 * made});
        else if (current_ + 1 < tracks_.size()) { ++current_; sent_ = 0; }
        else {
            if (speaker_->queued() == 0) { playing_ = false; device().sounding = false; }
            return;
        }
    }
}
void Music::tick(float) { feed(); }
float Music::next_change() const { return playing_ ? 0.05f : std::numeric_limits<float>::infinity(); }
void Music::crashed() {
    pause();
    show_page(0);
    scroll_to_top();
}
bool Music::back() {
    if (page() == 0) return false;
    show_page(0);
    return true;
}
std::vector<std::string> Music::contents() const {
    std::vector<std::string> names;
    for (const Track& t : tracks_) names.push_back(t.title);
    return names;
}
void Music::show(std::string_view name) {
    for (std::size_t i = 0; i < tracks_.size(); ++i) {
        if (tracks_[i].title != name) continue;
        if (i != current_) skip(static_cast<int>(i) - static_cast<int>(current_));
        show_page(1);
    }
}
void Music::list(Frame& f, Rect area) {
    const float scale = f.device().text_scale;
    const Rect view{area.x, area.y + 98, area.w, area.h - 98 - kCommands};
    Frame body = scrolled(f, view, 16 + 62 * scale * static_cast<float>(tracks_.size()));
    float y = view.y + 8;
    for (std::size_t i = 0; i < tracks_.size(); ++i, y += 62 * scale) {
        const Track& t = tracks_[i];
        const bool mine = started_ && i == current_;
        if (y < view.bottom() + 100) {
            const Rect badge{area.x + 20, y, 44, 44};
            body.fill(badge, f.device().accent);
            body.icon(mine && playing_ ? Icon::play : Icon::music, badge.inset(10), kWhite);
            body.paragraph(t.title, area.x + 78, y + 19 * scale, area.w - 98, 1, 20, {22, mine ? Weight::semibold : Weight::light, kWhite});
            body.paragraph(t.artist + " · " + minutes(t.sound.seconds()), area.x + 78, y + 41 * scale, area.w - 98, 1, 20, {15, Weight::regular, kGrey});
        }
        if (speaker_) body.spot(t.title, {area.x, y - 4, area.w, 56 * scale}, [this, i] { play(i); });
    }
    if (tracks_.empty()) body.text("No music", area.x + 20, view.y + 30, {20, Weight::light, kGrey});
}
void Music::now_playing(Frame& f, Rect area) {
    if (tracks_.empty()) { f.text("No music", area.x + 20, area.y + 128, {20, Weight::light, kGrey}); return; }
    const Track& t = tracks_[current_];
    const float bar_y = area.bottom() - kCommands - 46, names_y = bar_y - 44;
    const float art = std::min(area.w - 80, names_y - 30 - (area.y + 104));
    if (art > 48) {
        const Rect r{area.centre().x - art / 2, area.y + 104 + (names_y - 30 - (area.y + 104) - art) / 2, art, art};
        f.fill(r, f.device().accent);
        f.icon(Icon::music, r.inset(art * 0.28f), kWhite, 3);
    }
    f.paragraph(t.title, area.x + 20, names_y, area.w - 40, 1, 28, {26, Weight::light, kWhite});
    f.paragraph(t.artist, area.x + 20, names_y + 24, area.w - 40, 1, 20, {16, Weight::regular, kGrey});
    const Rect bar{area.x + 20, bar_y, area.w - 40, 6};
    const float length = t.sound.seconds(), done = length > 0 ? clamp01(position() / length) : 0;
    f.fill(bar, kLine);
    f.fill({bar.x, bar.y, bar.w * done, bar.h}, f.device().accent);
    f.text(minutes(position()), bar.x, bar.y + 28, {14, Weight::regular, kGrey});
    f.text_right(minutes(length), bar.right(), bar.y + 28, {14, Weight::regular, kGrey});
    for (int i = 0; i < 20; ++i)
        f.spot("Seek to " + std::to_string(i * 5) + "%", {bar.x + bar.w / 20 * static_cast<float>(i), bar.y - 16, bar.w / 20, 38},
               [this, to = length * static_cast<float>(i) / 20] { seek(to); });
}
void Music::build(Frame& f, Rect area) {
    header(f, area, "Music", {"Songs", "Now playing"});
    if (!speaker_) f.text_right("No sound output here", area.right() - 20, area.y + 22, {15, Weight::regular, kGrey});
    if (page() == 0) list(f, area);
    else now_playing(f, area);
    if (!speaker_ || tracks_.empty()) return;
    commands(f, area, {{Icon::previous, "Previous", [this] { skip(-1); }},
                       {playing_ ? Icon::pause : Icon::play, playing_ ? "Pause" : "Play", [this] { if (playing_) pause(); else resume(); }},
                       {Icon::next, "Next", [this] { skip(1); }}});
}
bool Music::card(Frame& f, Rect area) {
    f.fill(area, rgb(0x1C1C21));
    if (tracks_.empty()) return true;
    f.paragraph(tracks_[current_].title, area.x + 16, area.y + 39, area.w - 32, 1, 30, {26, Weight::light, kWhite});
    f.paragraph(tracks_[current_].artist, area.x + 16, area.y + 66, area.w - 32, 1, 20, {16, Weight::regular, kGrey});
    f.icon(playing_ ? Icon::play : Icon::pause, {area.x + 16, area.bottom() - 44, 24, 24}, kWhite);
    f.text(playing_ ? "Playing" : "Paused", area.x + 50, area.bottom() - 27, {16, Weight::regular, kWhite});
    return true;
}
} // namespace parama::apps
