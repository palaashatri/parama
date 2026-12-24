#include <algorithm>
#include <cctype>
#include "parama/apps/apps.hpp"
#include "parama/ui/picture.hpp"
namespace parama::apps {
using namespace ui;
namespace {
constexpr Color kWhite = rgb(0xffffff), kGrey = rgb(0xa9a9b2), kPlain = rgb(0x2A2A31);
constexpr float kEach = 3;
bool contains(std::string_view name, std::string_view typed) {
    return std::search(name.begin(), name.end(), typed.begin(), typed.end(), [](char a, char b) {
        return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
    }) != name.end();
}
} // namespace
Photos::Photos() {
    for (int i = 0; i < kPictures; ++i) photos_.push_back({i, i < 3 ? "Sunday, 20 December" : "Last week", false});
}
void Photos::draw_photo(Frame& f, Rect area, const Photo& photo) const {
    if (!photo.taken) return f.picture(area, photo.picture);
    // A taken picture fills its frame, cut at the edges like the built-in ones.
    Frame inside = f.clipped(area);
    Canvas* c = inside.canvas();
    if (!c) return;
    const Surface& s = *photo.taken;
    const float k = std::max(area.w / static_cast<float>(s.width()), area.h / static_cast<float>(s.height()));
    const float w = static_cast<float>(s.width()) * k, h = static_cast<float>(s.height()) * k;
    const float x = area.centre().x - w / 2, y = area.centre().y - h / 2;
    c->project(s, {{{x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}}});
}
void Photos::add(std::shared_ptr<const Surface> picture) {
    if (!picture || picture->width() <= 0 || picture->height() <= 0) return;
    // The oldest taken one makes room.
    if (std::ranges::count_if(photos_, [](const Photo& p) { return p.taken != nullptr; }) >= static_cast<std::ptrdiff_t>(kMaxTaken)) {
        for (std::size_t i = photos_.size(); i > 0; --i) {
            if (!photos_[i - 1].taken) continue;
            const int gone = static_cast<int>(i - 1);
            photos_.erase(photos_.begin() + gone);
            if (viewing_ == gone) viewing_ = -1;
            else if (viewing_ > gone) --viewing_;
            std::erase(selected_, gone);
            for (int& s : selected_) if (s > gone) --s;
            break;
        }
    }
    photos_.insert(photos_.begin(), Photo{0, "Today", false, std::move(picture)});
    if (viewing_ >= 0) ++viewing_; // the same one stays in front of the eyes
    for (int& s : selected_) ++s;
}
bool Photos::back() {
    if (menu_) menu_ = false;
    else if (viewing_ >= 0) { viewing_ = -1; slideshow_ = false; }
    else if (finding_) { finding_ = false; find_.clear(); }
    else if (selecting_) { selecting_ = false; selected_.clear(); }
    else return false;
    return true;
}
void Photos::type(std::string_view text) {
    if (finding_ && text != "\n" && find_.size() + text.size() <= 40) find_ += text;
}
void Photos::backspace() {
    if (finding_ && !find_.empty()) find_.pop_back();
}
void Photos::tick(float seconds) {
    if (!slideshow_ || viewing_ < 0 || photos_.empty()) return;
    shown_for_ += seconds;
    if (shown_for_ >= kEach) {
        shown_for_ = 0;
        viewing_ = (viewing_ + 1) % static_cast<int>(photos_.size());
    }
}
float Photos::next_change() const { return slideshow_ && viewing_ >= 0 ? kEach - shown_for_ : std::numeric_limits<float>::infinity(); }
void Photos::grid(Frame& f, Rect area) {
    const float scale = f.device().text_scale;
    const float top = area.y + 98;
    const float bottom = area.bottom() - (finding_ ? Keyboard::kHeight : kCommands);
    const int view = page();
    const float cell = (area.w - 8 - 8) / 3;
    const float rows = static_cast<float>(photos_.size()) / 3 + 2;
    Frame body = scrolled(f, {area.x, top, area.w, bottom - top}, rows * 129 + 140 * scale);
    float y = area.y + 105;
    if (finding_) {
        const Rect field{area.x + 20, y, area.w - 40, 40};
        body.outline(field, 2, kWhite);
        body.text(find_, field.x + 10, field.y + 27, {19, Weight::regular, kWhite});
        y += 50;
    }
    auto tile = [&](int index, Rect r) {
        const Photo& p = photos_[static_cast<std::size_t>(index)];
        const bool picked = std::ranges::find(selected_, index) != selected_.end();
        if (r.bottom() > top - 700 && r.y < bottom + 700) draw_photo(body, r, p);
        if (picked) {
            body.outline(r.inset(2), 4, kWhite);
            body.icon(Icon::check, {r.x + 8, r.y + 8, 28, 28}, kWhite, 5);
        }
        body.spot("Photo " + std::to_string(index + 1) + ", " + p.group + (picked ? ", selected" : ""), r, [this, index] {
            if (selecting_) {
                if (const auto it = std::ranges::find(selected_, index); it != selected_.end()) selected_.erase(it);
                else selected_.push_back(index);
            } else {
                viewing_ = index;
                shown_for_ = 0;
            }
        });
    };
    if (view == 0) {
        std::string group;
        std::vector<int> run;
        auto flush = [&] {
            if (run.empty()) return;
            body.text(group, area.x + 20, y + 18 * scale, {20, Weight::regular, kWhite});
            y += 32 * scale;
            std::size_t k = 0;
            if (run.size() >= 3 && group == photos_[0].group) { // the newest day leads with a large one
                tile(run[0], {area.x + 4, y, 2 * cell + 4, 254});
                tile(run[1], {area.x + 12 + 2 * cell, y, cell, 125});
                tile(run[2], {area.x + 12 + 2 * cell, y + 129, cell, 125});
                y += 258;
                k = 3;
            }
            for (int column = 0; k < run.size(); ++k) {
                tile(run[k], {area.x + 4 + static_cast<float>(column) * (cell + 4), y, cell, 125});
                if (++column == 3 || k + 1 == run.size()) { column = 0; y += 129; }
            }
            y += 12;
            run.clear();
        };
        for (int i = 0; i < static_cast<int>(photos_.size()); ++i) {
            const Photo& p = photos_[static_cast<std::size_t>(i)];
            if (!find_.empty() && !contains(p.group, find_)) continue;
            if (p.group != group) { flush(); group = p.group; }
            run.push_back(i);
        }
        flush();
    } else if (view == 1) {
        const int favourites = static_cast<int>(std::ranges::count_if(photos_, &Photo::favourite));
        const std::pair<std::string, int> albums[] = {{"Camera", static_cast<int>(photos_.size())}, {"Favourites", favourites}};
        for (const auto& [name, count] : albums) {
            const Rect r{area.x + 20, y, 44, 44};
            body.fill(r, f.device().accent);
            body.icon(Icon::photos, r.inset(10), kWhite);
            body.text(name, area.x + 80, y + 19 * scale, {22, Weight::light, kWhite});
            body.text(std::to_string(count) + (count == 1 ? " photo" : " photos"), area.x + 80, y + 39 * scale, {15, Weight::regular, kGrey});
            body.spot(name, {area.x, y - 4, area.w, 52}, [this] { show_page(0); });
            y += 64 * scale;
        }
    } else body.text("Nothing has been shared with you", area.x + 20, y + 30, {20, Weight::light, kGrey});
    if (finding_) {
        keyboard_.build(f, {area.x, bottom, area.w, Keyboard::kHeight}, [this](std::string_view t) { if (t == "\n") finding_ = false; else type(t); }, [this] { backspace(); });
        return;
    }
    if (selecting_) {
        commands(f, area, {{Icon::trash, "Delete", [this] {
                              std::ranges::sort(selected_, std::greater{});
                              for (const int i : selected_) if (i >= 0 && i < static_cast<int>(photos_.size())) photos_.erase(photos_.begin() + i);
                              selected_.clear();
                              selecting_ = false;
                          }},
                          {Icon::close, "Cancel", [this] { selecting_ = false; selected_.clear(); }}});
    } else {
        commands(f, area, {{Icon::camera, "Camera", [this] { if (open_camera) open_camera(); }},
                          {Icon::search, "Find", [this] { finding_ = true; show_page(0); scroll_to_top(); }},
                          {Icon::check, "Select", [this] { selecting_ = true; }},
                          {Icon::more, "More", [this] { menu_ = !menu_; }}});
    }
    if (menu_) {
        const Rect sheet{area.x, area.bottom() - kCommands - 56, area.w, 56};
        f.fill(sheet, kPlain);
        f.text("Slideshow", area.x + 20, sheet.y + 35, {19, Weight::regular, kWhite});
        f.spot("Slideshow", sheet, [this] { menu_ = false; if (!photos_.empty()) { viewing_ = 0; slideshow_ = true; shown_for_ = 0; } });
    }
}
void Photos::viewer(Frame& f, Rect area) {
    const int count = static_cast<int>(photos_.size());
    Photo& p = photos_[static_cast<std::size_t>(viewing_)];
    f.fill(area, rgb(0x000000));
    const float high = std::min(area.h - 2 * kCommands, area.w * 1.1f);
    const Rect picture{area.x, area.y + (area.h - kCommands - high) / 2, area.w, high};
    draw_photo(f, picture, p);
    on_swipe([this, count](int step) { viewing_ = (viewing_ + step + count) % count; shown_for_ = 0; });
    f.text(p.group, area.x + 20, area.y + 30, {18, Weight::regular, kWhite});
    f.spot("Previous photo", {picture.x, picture.y, picture.w / 2, picture.h}, [this, count] { viewing_ = (viewing_ + count - 1) % count; });
    f.spot("Next photo", {picture.centre().x, picture.y, picture.w / 2, picture.h}, [this, count] { viewing_ = (viewing_ + 1) % count; });
    commands(f, area, {{Icon::check, p.favourite ? "Unfavourite" : "Favourite", [this] { auto& photo = photos_[static_cast<std::size_t>(viewing_)]; photo.favourite = !photo.favourite; }},
                      {Icon::trash, "Delete", [this] {
                           photos_.erase(photos_.begin() + viewing_);
                           viewing_ = -1;
                           slideshow_ = false;
                       }}});
}
void Photos::build(Frame& f, Rect area) {
    if (viewing_ >= static_cast<int>(photos_.size())) viewing_ = -1;
    if (viewing_ >= 0) return viewer(f, area);
    header(f, area, "Photos", {"All", "Albums", "Shared"});
    grid(f, area);
}
bool Photos::card(Frame& f, Rect area) {
    if (photos_.empty()) f.picture(area, 0);
    else draw_photo(f, area, photos_.front());
    return true;
}
} // namespace parama::apps
