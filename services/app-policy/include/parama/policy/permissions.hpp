// What each app may reach. Nothing is reachable until the user says so, and
// saying no takes effect at once. No drawing, no operating system calls.
#pragma once
#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
namespace parama::policy {
enum class Permission { photos, internet, microphone, camera, contacts, other_files, count };
enum class Answer { never_asked, refused, allowed };
// Proof that access was allowed when it was taken. It stops working the moment
// the user changes their mind.
struct Grant {
    int app = 0;
    Permission what = Permission::count;
    std::uint64_t epoch = 0;
};
class Policy {
public:
    static constexpr std::size_t kMaxApps = 256, kMaxItems = 1000;
    Answer state(int app, Permission what) const;
    void set(int app, Permission what, bool allowed); // the user's switch
    std::optional<Grant> open(int app, Permission what, std::string_view when);
    bool use(const Grant& grant, std::string_view when); // false once revoked
    std::string_view last_used(int app, Permission what) const; // empty if never
    // The picker: the user chooses one photo, and only that one is readable.
    void pick(int app, std::uint64_t item);
    bool may_read(int app, std::uint64_t item) const;
    std::size_t picked(int app) const;
    void forget(int app); // uninstalled
    std::size_t apps() const { return apps_.size(); }
    int apps_that_asked() const;
private:
    struct Entry {
        Answer answer = Answer::never_asked;
        std::uint64_t epoch = 0;
        std::string used;
    };
    struct Record {
        std::array<Entry, static_cast<std::size_t>(Permission::count)> entries;
        std::set<std::uint64_t> items;
    };
    static bool known(Permission what) { return static_cast<unsigned>(what) < static_cast<unsigned>(Permission::count); }
    const Entry* entry(int app, Permission what) const;
    Record* record(int app); // null when there is no room for another app
    std::map<int, Record> apps_;
    std::uint64_t epochs_ = 0;
};
} // namespace parama::policy
