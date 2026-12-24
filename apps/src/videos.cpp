#include <algorithm>
#include <cmath>
#include "parama/apps/media.hpp"
namespace parama::apps {
using namespace ui;
namespace {
constexpr Color kWhite = rgb(0xffffff), kGrey = rgb(0xa9a9b2), kLine = rgb(0x3A3A42);
constexpr float kUnseen = 1; // seconds off the screen before it pauses
}
bool Videos::add(std::string title, std::span<const std::uint8_t> y4m) {
    if (clips_.size() >= kMaxClips) return false;
    auto movie = read_y4m(y4m);
    if (!movie) return false;
    if (title.size() > 60) title.resize(60);
    auto clip = std::make_unique<Clip>(Clip{std::move(title), std::move(*movie), {}});
    clip->movie.draw(0, clip->thumbnail);
    clips_.push_back(std::move(clip));
    return true;
}
void Videos::watch(std::size_t clip) {
    if (clip >= clips_.size()) return;
    watching_ = static_cast<int>(clip);
    at_ = unseen_ = 0;
    playing_ = true;
}
std::size_t Videos::frame() const {
    if (watching_ < 0) return 0;
    const Movie& m = clips_[static_cast<std::size_t>(watching_)]->movie;
    return std::min(static_cast<std::size_t>(std::max(0.0f, at_ * m.rate + 0.001f)), m.frames.size() - 1);
}
void Videos::tick(float seconds) {
    if (!playing_ || watching_ < 0) return;
    unseen_ += seconds;
    if (unseen_ > kUnseen) { playing_ = false; return; }
    const float length = clips_[static_cast<std::size_t>(watching_)]->movie.seconds();
    at_ = std::min(length, at_ + seconds);
    if (at_ >= length) playing_ = false;
}
float Videos::next_change() const {
    if (!playing_ || watching_ < 0) return std::numeric_limits<float>::infinity();
    return 1 / clips_[static_cast<std::size_t>(watching_)]->movie.rate;
}
void Videos::crashed() {
    playing_ = false;
    watching_ = -1;
    scroll_to_top();
}
bool Videos::back() {
    if (watching_ < 0) return false;
    watching_ = -1;
    playing_ = false;
    return true;
}
std::vector<std::string> Videos::contents() const {
    std::vector<std::string> names;
    for (const auto& c : clips_) names.push_back(c->title);
    return names;
}
void Videos::show(std::string_view name) {
    for (std::size_t i = 0; i < clips_.size(); ++i)
        if (clips_[i]->title == name) watch(i);
}
void Videos::build(Frame& f, Rect area) {
    const float scale = f.device().text_scale;
    if (watching_ < 0) {
        header(f, area, "Videos", {"All"});
        const Rect view{area.x, area.y + 98, area.w, area.h - 98};
        Frame body = scrolled(f, view, 16 + 80 * static_cast<float>(clips_.size()));
        float y = view.y + 8;
        for (std::size_t i = 0; i < clips_.size(); ++i, y += 80) {
            const Clip& c = *clips_[i];
            draw_surface(body, c.thumbnail, {area.x + 20, y, 88, 66});
            body.paragraph(c.title, area.x + 122, y + 26 * scale, area.w - 142, 1, 20, {22, Weight::light, kWhite});
            body.paragraph(minutes(c.movie.seconds()) + " · no sound", area.x + 122, y + 50 * scale, area.w - 142, 1, 20, {15, Weight::regular, kGrey});
            body.spot(c.title, {area.x, y - 4, area.w, 74}, [this, i] { watch(i); });
        }
        if (clips_.empty()) body.text("No videos", area.x + 20, view.y + 30, {20, Weight::light, kGrey});
        return;
    }
    const Clip& c = *clips_[static_cast<std::size_t>(watching_)];
    if (f.drawing()) {
        unseen_ = 0;
        c.movie.draw(frame(), picture_);
    }
    f.paragraph(c.title, area.x + 20, area.y + 30, area.w - 40, 1, 24, {19, Weight::regular, kWhite});
    const float bar_y = area.bottom() - kCommands - 40;
    draw_surface(f, picture_, {area.x, area.y + 46, area.w, bar_y - 22 - (area.y + 46)});
    const Rect bar{area.x + 20, bar_y, area.w - 40, 6};
    const float length = c.movie.seconds();
    f.fill(bar, kLine);
    f.fill({bar.x, bar.y, bar.w * clamp01(at_ / length), bar.h}, f.device().accent);
    f.text(minutes(at_), bar.x, bar.y + 28, {14, Weight::regular, kGrey});
    f.text_right(minutes(length), bar.right(), bar.y + 28, {14, Weight::regular, kGrey});
    for (int i = 0; i < 20; ++i)
        f.spot("Seek to " + std::to_string(i * 5) + "%", {bar.x + bar.w / 20 * static_cast<float>(i), bar.y - 16, bar.w / 20, 38},
               [this, to = length * static_cast<float>(i) / 20] { at_ = to; unseen_ = 0; });
    commands(f, area, {{playing_ ? Icon::pause : Icon::play, playing_ ? "Pause" : "Play", [this] {
                            if (playing_) { playing_ = false; return; }
                            if (at_ >= clips_[static_cast<std::size_t>(watching_)]->movie.seconds()) at_ = 0;
                            unseen_ = 0;
                            playing_ = true;
                        }},
                       {Icon::list, "All videos", [this] { back(); }}});
}
bool Videos::card(Frame& f, Rect area) {
    f.fill(area, rgb(0x1C1C21));
    if (watching_ >= 0) draw_surface(f, picture_, area);
    else if (!clips_.empty()) draw_surface(f, clips_.front()->thumbnail, area);
    return true;
}
} // namespace parama::apps
