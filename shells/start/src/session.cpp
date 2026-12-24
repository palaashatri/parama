#include "parama/start/session.hpp"
#include <algorithm>
#include <cctype>
#include <limits>
namespace parama::start {
namespace {
constexpr std::size_t kMaxFaces = 4, kMaxTitle = 48, kMaxBody = 200, kMaxName = 40;
void limit(std::string& s, std::size_t bytes) {
    if (s.size() <= bytes) return;
    s.resize(bytes);
    while (!s.empty() && (static_cast<unsigned char>(s.back()) & 0xc0) == 0x80) s.pop_back();
    if (!s.empty() && static_cast<unsigned char>(s.back()) >= 0xc0) s.pop_back();
}
App bounded(App a) {
    limit(a.name, kMaxName);
    limit(a.saved, kMaxTitle);
    if (a.faces.size() > kMaxFaces) a.faces.resize(kMaxFaces);
    if (a.faces.empty()) a.faces.emplace_back();
    for (Face& f : a.faces) { limit(f.title, kMaxTitle); limit(f.body, kMaxBody); limit(f.big, 8); limit(f.corner, 8); }
    a.count = std::clamp(a.count, 0, 999);
    return a;
}
char lower(char c) { return static_cast<char>(std::tolower(static_cast<unsigned char>(c))); }
// 0 if the name starts with what was typed, 1 if a later word does, -1 if not.
int rank(std::string_view name, std::string_view typed) {
    for (std::size_t i = 0; i + typed.size() <= name.size(); ++i) {
        if (i > 0 && name[i - 1] != ' ') continue;
        if (std::equal(typed.begin(), typed.end(), name.begin() + static_cast<std::ptrdiff_t>(i), [](char a, char b) { return lower(a) == lower(b); }))
            return i == 0 ? 0 : 1;
    }
    return -1;
}
} // namespace
Session::Session(std::vector<App> apps) {
    for (App& a : apps) if (!app(a.id) && apps_.size() < kMaxApps) apps_.push_back(bounded(std::move(a)));
    std::ranges::sort(apps_, [](const App& a, const App& b) {
        return std::ranges::lexicographical_compare(a.name, b.name, {}, lower, lower);
    });
}
const App* Session::app(int id) const {
    const auto it = std::ranges::find(apps_, id, &App::id);
    return it == apps_.end() ? nullptr : &*it;
}
App* Session::find(int id) {
    const auto it = std::ranges::find(apps_, id, &App::id);
    return it == apps_.end() ? nullptr : &*it;
}
void Session::update(App next) {
    App* old = find(next.id);
    if (!old) return;
    next.name = old->name; next.icon = old->icon; next.android = old->android; // an app cannot disguise itself
    *old = bounded(std::move(next));
    ++records_[old->id].revision;
    ++changes_;
}
std::uint32_t Session::revision(int id) const {
    const auto it = records_.find(id);
    return it == records_.end() ? 0 : it->second.revision;
}
void Session::install(int id, ui::Page& page, unsigned asks) {
    if (!app(id)) return;
    records_[id].page = &page;
    records_[id].asks = asks;
    if (font_) page.attach(*font_, device);
}
void Session::permits(int id, unsigned asks) {
    if (app(id)) records_[id].asks = asks;
}
ui::Page* Session::program(int id) {
    const auto it = records_.find(id);
    return it == records_.end() ? nullptr : it->second.page;
}
void Session::attach(ui::Font& font) {
    font_ = &font;
    for (auto& [id, record] : records_) if (record.page) record.page->attach(font, device);
}
void Session::open(int id) {
    App* a = find(id);
    if (!a) return;
    Record& r = records_[id];
    if (r.uses < std::numeric_limits<int>::max()) ++r.uses;
    r.opened = ++opens_;
    std::erase(running_, id);
    running_.insert(running_.begin(), id);
    if (a->state == Attention::stopped) {
        a->state = Attention::normal;
        a->saved.clear();
        ++r.revision;
        ++changes_;
    }
}
void Session::close(int id) { std::erase(running_, id); ++changes_; }
void Session::crash(int id) {
    App* a = find(id);
    if (!a) return;
    a->saved.clear();
    if (ui::Page* page = program(id)) {
        a->saved = page->saved_note();
        limit(a->saved, kMaxTitle);
        page->pointer_cancel();
        page->crashed();
    }
    a->state = Attention::stopped;
    std::erase(running_, id);
    ++records_[id].revision;
    ++changes_;
}
int Session::uses(int id) const {
    const auto it = records_.find(id);
    return it == records_.end() ? 0 : it->second.uses;
}
std::uint64_t Session::opened_at(int id) const {
    const auto it = records_.find(id);
    return it == records_.end() ? 0 : it->second.opened;
}
void Session::notify(Notice n) {
    if (!app(n.app)) return;
    limit(n.title, kMaxTitle); limit(n.body, kMaxBody); limit(n.time, 8);
    notices_.insert(notices_.begin(), std::move(n));
    if (notices_.size() > kMaxNotices) notices_.resize(kMaxNotices);
    ++changes_;
}
void Session::clear_notices() {
    notices_.clear();
    for (App& a : apps_) {
        if (a.count == 0 && a.state != Attention::fresh) continue;
        a.count = 0;
        if (a.state == Attention::fresh) a.state = Attention::normal;
        ++records_[a.id].revision;
    }
    ++changes_;
}
void Session::advance(float seconds) {
    for (auto& [id, record] : records_) if (record.page) record.page->advance(seconds);
}
float Session::next_change() const {
    float soonest = std::numeric_limits<float>::infinity();
    for (const auto& [id, record] : records_) if (record.page) soonest = std::min(soonest, record.page->next_change());
    return soonest;
}
std::vector<Found> Session::search(std::string_view typed) const {
    std::vector<Found> all;
    for (int wanted = 0; wanted < 2; ++wanted)
        for (const App& a : apps_) if (rank(a.name, typed) == wanted) all.push_back({a.id});
    int things = 0;
    for (const App& a : apps_) {
        const auto it = records_.find(a.id);
        if (it == records_.end() || !it->second.page) continue;
        for (std::string& thing : it->second.page->contents()) {
            if (things >= 20 || rank(thing, typed) < 0) continue;
            ++things;
            all.push_back({a.id, std::move(thing)});
        }
    }
    return all;
}
std::vector<apps::Info> Session::installed() const {
    std::vector<apps::Info> all;
    for (const App& a : apps_) {
        const auto it = records_.find(a.id);
        all.push_back({a.id, a.name, a.icon, it == records_.end() ? 0u : it->second.asks, a.android});
    }
    return all;
}
void Session::stop(int id) {
    if (ui::Page* page = program(id)) { page->pointer_cancel(); page->crashed(); }
    close(id);
}
void Session::uninstall(int id) {
    stop(id); // what it was doing ends with it
    std::erase_if(apps_, [id](const App& a) { return a.id == id; });
    std::erase(running_, id);
    std::erase_if(notices_, [id](const Notice& n) { return n.app == id; });
    records_.erase(id);
    policy.forget(id);
    ++changes_;
}
} // namespace parama::start
