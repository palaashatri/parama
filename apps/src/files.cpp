#include <algorithm>
#include <cctype>
#include "parama/apps/apps.hpp"
namespace parama::apps {
using namespace ui;
namespace {
constexpr Color kWhite = rgb(0xffffff), kGrey = rgb(0xa9a9b2), kPlain = rgb(0x2A2A31);
constexpr std::size_t kMaxName = 80, kMaxEntries = 4000;
bool contains(std::string_view name, std::string_view typed) {
    return std::search(name.begin(), name.end(), typed.begin(), typed.end(), [](char a, char b) {
        return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
    }) != name.end();
}
Icon icon_for(std::string_view name, bool folder) {
    if (folder) return Icon::files;
    return name.ends_with(".wav") || name.ends_with(".ogg") ? Icon::music : name.ends_with(".jpg") ? Icon::photos : Icon::file;
}
} // namespace
Files::Files() {
    auto file = [](std::string name, std::string detail, std::uint64_t bytes, int age) {
        return Node{std::move(name), std::move(detail), bytes, age, false, {}};
    };
    auto folder = [&](std::string name, int items, const char* stem, const char* kind, int age) {
        Node n{std::move(name), "", 0, age, true, {}};
        for (int i = 1; i <= items; ++i) n.inside.push_back(file(std::string(stem) + " " + std::to_string(i) + kind, "240 KB", 245760, age + i % 40));
        return n;
    };
    roots_[0] = {"Phone", "", 0, 0, true, {
        folder("Documents", 18, "Document", ".pdf", 2), folder("Downloads", 7, "Download", ".pdf", 3),
        folder("Music", 212, "Track", ".ogg", 20), folder("Pictures", 1040, "Picture", ".jpg", 4),
        file("Lease renewal.pdf", "240 KB, today", 245760, 0), file("Marks sheet.pdf", "96 KB, yesterday", 98304, 1),
        file("Voice memo 14.wav", "3.1 MB, 19 December", 3250586, 4)}};
    roots_[1] = {"Card", "", 0, 0, true, {folder("Camera", 120, "Photo", ".jpg", 6), folder("Backup", 1204, "Backup", ".bin", 0)}};
    roots_[2] = {"Recent", "", 0, 0, true, {roots_[0].inside[4], roots_[0].inside[5], roots_[0].inside[6]}};
}
Files::Node& Files::place() {
    Node* n = &roots_[root_];
    for (const std::size_t i : path_) n = &n->inside[i];
    return *n;
}
const Files::Node& Files::place() const { return const_cast<Files*>(this)->place(); }
std::vector<std::size_t> Files::visible() const {
    const Node& here = place();
    std::vector<std::size_t> order;
    for (std::size_t i = 0; i < here.inside.size(); ++i)
        if (find_.empty() || contains(here.inside[i].name, find_)) order.push_back(i);
    if (newest_) std::ranges::stable_sort(order, {}, [&here](std::size_t i) { return here.inside[i].age; });
    return order;
}
void Files::open_entry(std::size_t index) {
    const Node& here = place();
    if (index >= here.inside.size()) return;
    const std::string& name = here.inside[index].name;
    if (selecting_) {
        if (const auto it = std::ranges::find(selected_, name); it != selected_.end()) selected_.erase(it);
        else selected_.push_back(name);
    } else if (here.inside[index].folder) {
        path_.push_back(index);
        finding_ = false;
        find_.clear();
        marked_.clear();
        scroll_to_top();
    } else marked_ = name; // nothing on the phone can open it yet
}
bool Files::back() {
    if (menu_) menu_ = false;
    else if (finding_) { finding_ = false; find_.clear(); }
    else if (selecting_) { selecting_ = false; selected_.clear(); }
    else if (!path_.empty()) { path_.pop_back(); scroll_to_top(); }
    else return false;
    return true;
}
void Files::type(std::string_view text) {
    if (finding_ && find_.size() + text.size() <= 40 && text != "\n") find_ += text;
}
void Files::backspace() {
    if (!finding_ || find_.empty()) return;
    while (find_.size() > 1 && (static_cast<unsigned char>(find_.back()) & 0xc0) == 0x80) find_.pop_back();
    find_.pop_back();
}
void Files::add(std::string name, std::string detail) {
    if (roots_[0].inside.size() >= kMaxEntries) return;
    name.resize(std::min(name.size(), kMaxName));
    roots_[0].inside.push_back({std::move(name), std::move(detail), 0, 0, false, {}});
}
std::vector<std::string> Files::contents() const {
    std::vector<std::string> names;
    for (const Node& n : roots_[0].inside) names.push_back(n.name);
    return names;
}
void Files::show(std::string_view name) {
    root_ = 0;
    path_.clear();
    finding_ = selecting_ = menu_ = false;
    find_.clear();
    marked_ = name;
    show_page(0);
    scroll_to_top();
}
void Files::phone(Frame& f, Rect area) {
    const float scale = f.device().text_scale, pitch = 64 * scale;
    root_ = path_.empty() ? page() : root_;
    if (path_.empty()) header(f, area, "Files", {"Phone", "Card", "Recent"});
    else header(f, area, "Files", {place().name});
    const float top = area.y + 104;
    const float bottom = area.bottom() - (finding_ ? Keyboard::kHeight : kCommands);
    const auto order = visible();
    Frame body = scrolled(f, {area.x, top, area.w, bottom - top}, 20 + pitch * static_cast<float>(order.size()) + (finding_ ? 50 : 0));
    float y = area.y + 115;
    if (finding_) {
        const Rect field{area.x + 20, y - 8, area.w - 40, 40};
        body.outline(field, 2, kWhite);
        body.text(find_, field.x + 10, field.y + 27, {19, Weight::regular, kWhite});
        y += 50;
    }
    for (const std::size_t i : order) {
        if (y > bottom + 700) break; // the scroller cannot pass these yet
        const Node& n = place().inside[i];
        const bool picked = std::ranges::find(selected_, n.name) != selected_.end();
        std::string count = std::to_string(n.inside.size());
        for (std::size_t at = count.size(); at > 3; at -= 3) count.insert(at - 3, ",");
        const std::string detail = n.folder ? count + " items" : n.detail;
        const Rect badge{area.x + 20, y, 44, 44};
        if (y < bottom && y + pitch > top - 700) {
            body.fill(badge, n.folder ? f.device().accent : kPlain);
            body.icon(picked ? Icon::check : icon_for(n.name, n.folder), badge.inset(10), kWhite);
            if (marked_ == n.name) body.outline({area.x + 12, y - 6, area.w - 24, 56}, 2, kWhite);
            body.text(n.name, area.x + 80, y + 18.6f * scale, {22, Weight::light, kWhite});
            body.text(detail, area.x + 80, y + 39 * scale, {15, Weight::regular, kGrey});
        }
        std::string name = n.name;
        if (n.folder) name += ", folder, " + detail;
        if (picked) name += ", selected";
        body.spot(std::move(name), {area.x, y - 6, area.w, pitch - 4}, [this, i] { open_entry(i); });
        y += pitch;
    }
    if (order.empty()) body.text("Nothing here", area.x + 20, y + 24, {20, Weight::light, kGrey});
    if (finding_) {
        keyboard_.build(f, {area.x, bottom, area.w, Keyboard::kHeight}, [this](std::string_view t) { if (t == "\n") finding_ = false; else type(t); }, [this] { backspace(); });
        return;
    }
    auto new_folder = [this] {
        Node& here = place();
        if (here.inside.size() >= kMaxEntries) return;
        std::string name = "New folder";
        for (int i = 2; std::ranges::find(here.inside, name, &Node::name) != here.inside.end(); ++i) name = "New folder " + std::to_string(i);
        here.inside.push_back({name, "", 0, 0, true, {}});
        marked_ = name;
    };
    if (selecting_) {
        commands(f, area, {{Icon::trash, "Delete", [this] {
                              Node& here = place();
                              std::erase_if(here.inside, [this](const Node& n) { return std::ranges::find(selected_, n.name) != selected_.end(); });
                              selected_.clear();
                              selecting_ = false;
                          }},
                          {Icon::close, "Cancel", [this] { selecting_ = false; selected_.clear(); }}});
    } else {
        commands(f, area, {{Icon::plus, "New folder", new_folder},
                          {Icon::search, "Find", [this] { finding_ = true; scroll_to_top(); }},
                          {Icon::check, "Select", [this] { selecting_ = true; }},
                          {Icon::more, "More", [this] { menu_ = !menu_; }}});
    }
    if (menu_) {
        const Rect sheet{area.x, area.bottom() - kCommands - 56, area.w, 56};
        f.fill(sheet, kPlain);
        const char* label = newest_ ? "Usual order" : "Newest first";
        f.text(label, area.x + 20, sheet.y + 35, {19, Weight::regular, kWhite});
        f.spot(label, sheet, [this] { newest_ = !newest_; menu_ = false; scroll_to_top(); });
    }
}
void Files::window(Frame& f, Rect area) {
    const float side = 170;
    const char* places[] = {"Phone", "Card", "Recent"};
    float y = area.y + 12;
    for (int i = 0; i < 3; ++i) {
        const Rect item{area.x, y, side, 39};
        if (i == root_) f.fill(item, kPlain);
        f.text(places[i], area.x + 16, y + 25, {18, Weight::regular, kWhite});
        f.spot(places[i], item, [this, i] { root_ = i; path_.clear(); show_page(i); scroll_to_top(); });
        y += 39;
    }
    f.fill({area.x + side, area.y, 1, area.h}, rgb(0x3A3A42));
    const auto order = visible();
    const float left = area.x + side + 15, cell_w = 118, cell_h = 111, gap = 8;
    const int columns = std::max(1, static_cast<int>((area.right() - left - 6) / (cell_w + gap)));
    const float rows = static_cast<float>((static_cast<int>(order.size()) + columns - 1) / columns);
    Frame body = scrolled(f, {left, area.y, area.right() - left, area.h}, 30 + rows * (cell_h + gap));
    for (std::size_t k = 0; k < order.size() && k < 200; ++k) {
        const Node& n = place().inside[order[k]];
        const float x = left + static_cast<float>(static_cast<int>(k) % columns) * (cell_w + gap);
        const float top = area.y + 14 + static_cast<float>(static_cast<int>(k) / columns) * (cell_h + gap);
        const Rect badge{x + 27, top + 10, 64, 64};
        body.fill(badge, n.folder ? f.device().accent : kPlain);
        body.icon(icon_for(n.name, n.folder), badge.inset(14), kWhite);
        float line = top + 96;
        for (const std::string& part : body.wrap(n.name, cell_w - 4, 2, {16, Weight::regular, kWhite})) {
            body.text_centre(part, x + cell_w / 2 - 1, line, {16, Weight::regular, kWhite});
            line += 19.2f;
        }
        body.spot(n.name, {x, top, cell_w, cell_h}, [this, i = order[k]] { open_entry(i); });
    }
}
void Files::build(Frame& f, Rect area) {
    if (area.w >= 560) window(f, area);
    else phone(f, area);
}
bool Files::card(Frame& f, Rect area) {
    f.fill(area, rgb(0x1C1C21));
    float y = area.y + 16;
    for (const Node& n : roots_[0].inside) {
        if (y + 24 > area.bottom() - 16) break;
        f.icon(icon_for(n.name, n.folder), {area.x + 16, y, 24, 24}, kWhite);
        f.text(n.name, area.x + 52, y + 17, {18, Weight::regular, kWhite});
        y += 36;
        if (y > area.y + 120) break;
    }
    return true;
}
} // namespace parama::apps
