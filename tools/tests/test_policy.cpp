// The security rules, one test each: nothing is reachable unless the user said
// so, saying no stops access straight away, and guessing a PIN is slowed down.
#include "check.hpp"
#include <algorithm>
#include <random>
#include <set>
#include "parama/policy/guard.hpp"
#include "parama/policy/permissions.hpp"
using namespace parama::policy;
namespace {
constexpr int kNotes = 1, kOther = 2;
void test_default_deny() {
    Policy p;
    for (int i = 0; i < static_cast<int>(Permission::count); ++i) {
        const auto what = static_cast<Permission>(i);
        CHECK(p.state(kNotes, what) == Answer::never_asked);
        CHECK(!p.open(kNotes, what, "now"));
    }
    CHECK(!p.may_read(kNotes, 7));
    // A value outside the list, and apps nobody has heard of, get nothing.
    CHECK(!p.open(kNotes, static_cast<Permission>(99), "now") && !p.open(-5, Permission::count, "now"));
    p.set(kNotes, static_cast<Permission>(99), true);
    CHECK(p.state(kNotes, static_cast<Permission>(99)) == Answer::refused);
}
void test_grant_and_revoke() {
    Policy p;
    p.set(kNotes, Permission::microphone, true);
    CHECK(p.state(kNotes, Permission::microphone) == Answer::allowed);
    CHECK(p.state(kNotes, Permission::camera) == Answer::never_asked); // one switch, one thing
    CHECK(p.state(kOther, Permission::microphone) == Answer::never_asked); // one app
    const auto grant = p.open(kNotes, Permission::microphone, "Monday, 18:20");
    CHECK(grant && p.use(*grant, "Monday, 18:21") && p.last_used(kNotes, Permission::microphone) == "Monday, 18:21");
    p.set(kNotes, Permission::microphone, false);
    CHECK(!p.use(*grant, "Tuesday")); // what was already open stops too
    CHECK(p.last_used(kNotes, Permission::microphone) == "Monday, 18:21"); // a refusal is not a use
    CHECK(!p.open(kNotes, Permission::microphone, "Tuesday"));
    p.set(kNotes, Permission::microphone, true);
    CHECK(!p.use(*grant, "Wednesday")); // an old handle never comes back to life
    CHECK(p.open(kNotes, Permission::microphone, "Wednesday"));
}
void test_picker() {
    Policy p;
    // Photos are picked one at a time: the switch alone reveals none of them.
    p.pick(kNotes, 3);
    CHECK(p.state(kNotes, Permission::photos) == Answer::allowed);
    CHECK(p.may_read(kNotes, 3) && !p.may_read(kNotes, 4) && !p.may_read(kOther, 3));
    p.set(kNotes, Permission::photos, false);
    CHECK(!p.may_read(kNotes, 3));
    p.set(kNotes, Permission::photos, true);
    CHECK(!p.may_read(kNotes, 3)); // picked again, not restored
}
void test_bounds_and_forget() {
    Policy p;
    for (std::uint64_t item = 0; item < 100000; ++item) p.pick(kNotes, item);
    CHECK(p.picked(kNotes) == Policy::kMaxItems);
    for (int app = 10; app < 100000; ++app) p.set(app, Permission::internet, true);
    CHECK(p.apps() <= Policy::kMaxApps);
    CHECK(p.state(99999, Permission::internet) == Answer::never_asked && !p.open(99999, Permission::internet, "now"));
    Policy q;
    q.set(kNotes, Permission::contacts, false);
    q.set(kOther, Permission::contacts, true);
    CHECK(q.apps_that_asked() == 2);
    const auto grant = q.open(kOther, Permission::contacts, "now");
    q.forget(kOther);
    CHECK(q.apps_that_asked() == 1 && q.state(kOther, Permission::contacts) == Answer::never_asked);
    CHECK(grant && !q.use(*grant, "later"));
}
void test_guard() {
    int checks = 0;
    Guard g([&checks](std::string_view pin) { ++checks; return pin == "4826"; });
    double now = 1000;
    for (int i = 0; i < 4; ++i) { CHECK(g.enter("0000", now) == Attempt::wrong); CHECK(g.wait(now) == 0); }
    CHECK(g.enter("0000", now) == Attempt::wrong);
    CHECK(g.wait(now) == 30); // the fifth wrong guess starts the delay
    const int before = checks;
    CHECK(g.enter("4826", now + 29.9) == Attempt::too_soon); // even the right PIN waits
    CHECK(checks == before);                                 // and is not even looked at
    CHECK(g.enter("4826", now - 500) == Attempt::too_soon);  // a clock set back does not help
    now += 30;
    CHECK(g.enter("1111", now) == Attempt::wrong && g.wait(now) == 60); // doubling
    for (int i = 0; i < 40; ++i) { now += g.wait(now); CHECK(g.enter("2222", now) == Attempt::wrong); }
    CHECK(g.wait(now) == 24 * 60 * 60); // never more than a day
    now += g.wait(now);
    CHECK(g.enter("4826", now) == Attempt::right && g.wait(now) == 0 && g.failed() == 0);
    CHECK(g.enter("0000", now) == Attempt::wrong && g.wait(now) == 0); // counting starts again
    for (const char* bad : {"", "1", "123", "abcd", "12345678901234567890", "12\0""4"}) CHECK(g.enter(bad, now) == Attempt::wrong);
    CHECK(g.failed() == 1); // nonsense is not counted as a guess, nor shown to the checker
}
void test_keypad_order() {
    std::mt19937 random(3);
    std::set<std::string> seen;
    for (int i = 0; i < 50; ++i) {
        const std::string order = keypad(random);
        std::string sorted = order;
        std::ranges::sort(sorted);
        CHECK(sorted == "0123456789");
        seen.insert(order);
    }
    CHECK(seen.size() > 40); // a different layout nearly every time
}
} // namespace
int main() {
    test_default_deny();
    test_grant_and_revoke();
    test_picker();
    test_bounds_and_forget();
    test_guard();
    test_keypad_order();
    if (failures == 0) std::printf("PASS  app policy\n");
    return failures == 0 ? 0 : 1;
}
