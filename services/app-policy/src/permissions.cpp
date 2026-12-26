#include "parama/policy/permissions.hpp"
#include <algorithm>
namespace parama::policy {
const Policy::Entry* Policy::entry(int app, Permission what) const {
    if (!known(what)) return nullptr;
    const auto it = apps_.find(app);
    return it == apps_.end() ? nullptr : &it->second.entries[static_cast<std::size_t>(what)];
}
Policy::Record* Policy::record(int app) {
    if (const auto it = apps_.find(app); it != apps_.end()) return &it->second;
    if (apps_.size() >= kMaxApps) return nullptr;
    return &apps_[app];
}
Answer Policy::state(int app, Permission what) const {
    if (!known(what)) return Answer::refused;
    const Entry* e = entry(app, what);
    return e ? e->answer : Answer::never_asked;
}
void Policy::set(int app, Permission what, bool allowed) {
    if (!known(what)) return;
    Record* r = record(app);
    if (!r) return;
    Entry& e = r->entries[static_cast<std::size_t>(what)];
    e.answer = allowed ? Answer::allowed : Answer::refused;
    e.epoch = ++epochs_;
    if (!allowed && what == Permission::photos) r->items.clear();
}
std::optional<Grant> Policy::open(int app, Permission what, std::string_view when) {
    const Entry* e = entry(app, what);
    if (!e || e->answer != Answer::allowed) return std::nullopt;
    const Grant grant{app, what, e->epoch};
    use(grant, when);
    return grant;
}
bool Policy::use(const Grant& grant, std::string_view when) {
    const Entry* found = entry(grant.app, grant.what);
    if (!found || found->answer != Answer::allowed || found->epoch != grant.epoch) return false;
    apps_.at(grant.app).entries[static_cast<std::size_t>(grant.what)].used = std::string(when.substr(0, 40));
    return true;
}
std::string_view Policy::last_used(int app, Permission what) const {
    const Entry* e = entry(app, what);
    return e ? std::string_view(e->used) : std::string_view();
}
void Policy::pick(int app, std::uint64_t item) {
    Record* r = record(app);
    if (!r) return;
    if (state(app, Permission::photos) != Answer::allowed) set(app, Permission::photos, true);
    if (r->items.size() < kMaxItems) r->items.insert(item);
}
bool Policy::may_read(int app, std::uint64_t item) const {
    const auto it = apps_.find(app);
    return it != apps_.end() && state(app, Permission::photos) == Answer::allowed && it->second.items.contains(item);
}
std::size_t Policy::picked(int app) const {
    const auto it = apps_.find(app);
    return it == apps_.end() ? 0 : it->second.items.size();
}
void Policy::forget(int app) { apps_.erase(app); }
int Policy::apps_that_asked() const {
    return static_cast<int>(std::ranges::count_if(apps_, [](const auto& a) {
        return std::ranges::any_of(a.second.entries, [](const Entry& e) { return e.answer != Answer::never_asked; });
    }));
}
} // namespace parama::policy
