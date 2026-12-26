// Phone and Messages over the practice line, driven by what is on the screen.
#include "screen.hpp"
#include "parama/apps/comms.hpp"
#include "practice_line.hpp"
using namespace parama;
using namespace parama::apps;
using policy::Permission;
namespace {
const Contacts kContacts{{"Meera", "555-0101"}, {"Arjun", "555-0102"}, {"Dad", "555-0103"}};
struct Rig {
    ui::Device device;
    policy::Policy policy;
    preview::PracticeLine line;
    Phone phone;
    Messages messages;
    explicit Rig(ui::Font& f, bool connected = true)
        : phone(connected ? &line : nullptr, kContacts, policy, 1), messages(connected ? &line : nullptr, kContacts, policy, 2) {
        phone.attach(f, device);
        messages.attach(f, device);
        policy.set(1, Permission::contacts, true);
        policy.set(2, Permission::contacts, true);
    }
    void run(ui::Page& page, Screen& s, float seconds) {
        for (float t = 0; t < seconds; t += 0.05f) { line.advance(0.05f); page.advance(0.05f); s.draw(); }
    }
};
void test_phone(ui::Font& f) {
    Rig r(f);
    Screen s{r.phone};
    for (const char* key : {"Key 5", "Key 5", "Key 5", "Key 0", "Key 1", "Key 9"}) CHECK(s.tap(key));
    CHECK(s.tap("Delete digit") && s.tap("Key 1"));
    CHECK(r.phone.dialled() == "555011");
    r.phone.type("x-1 !");
    CHECK(r.phone.dialled() == "555011-1"); // only what a number is made of
    for (int i = 0; i < 40; ++i) r.phone.type("9");
    CHECK(r.phone.dialled().size() == Phone::kMaxNumber);
    while (!r.phone.dialled().empty()) r.phone.backspace();
    CHECK(s.tap("Call") && r.line.call() == Line::Call::none); // nothing dialled
    r.phone.type("555-0101");
    s.named();
    CHECK(s.tap("Call") && r.line.call() == Line::Call::calling);
    r.run(r.phone, s, 2.5f);
    CHECK(r.line.call() == Line::Call::connected && s.has("End call") && r.phone.next_change() <= 1);
    s.named();
    CHECK(s.tap("End call") && r.line.call() == Line::Call::none);
    r.run(r.phone, s, 0.2f);
    CHECK(r.phone.log() == 1 && !s.has("End call"));

    int rung = 0;
    std::string missed;
    r.phone.ring = [&] { ++rung; };
    r.phone.missed = [&](const std::string& who) { missed = who; };
    r.line.ring("555-0103");
    r.run(r.phone, s, 0.5f);
    CHECK(rung == 1 && s.has("Answer") && s.has("Decline"));
    CHECK(s.tap("Answer") && r.line.call() == Line::Call::connected);
    CHECK(s.tap("End call"));
    r.run(r.phone, s, 0.2f);
    CHECK(missed.empty() && r.phone.log() == 2);
    r.line.ring("555-0103");
    r.run(r.phone, s, preview::PracticeLine::kGivesUp + 1);
    CHECK(missed == "Dad" && r.phone.log() == 3 && rung == 2);
    int looked = 0;
    r.phone.changed = [&] { ++looked; };
    CHECK(r.phone.unseen() == 1);
    CHECK(s.tap("Recent"));
    s.draw(); // looked at
    CHECK(r.phone.unseen() == 0 && looked == 1);
    CHECK(r.phone.back());
    s.wait(1);
    r.phone.record("555-0102", Phone::Kind::missed, "1:00");
    CHECK(r.phone.unseen() == 1 && looked == 2 && r.phone.log() == 4);

    CHECK(s.tap("Recent") && s.has("Dad, missed"));
    s.draw();
    CHECK(r.phone.unseen() == 0);
    CHECK(s.tap("Contacts") && s.tap("Arjun") && r.line.call() == Line::Call::calling);
    r.line.hang_up();
    r.run(r.phone, s, 0.2f);
    // Without permission the names go, at once.
    r.policy.set(1, Permission::contacts, false);
    CHECK(!s.has("Arjun") && s.has("Contacts are off"));
    CHECK(s.tap("Recent") && !s.has("Dad") && s.has("555-0103, missed"));
    r.line.ring("555-0102");
    r.run(r.phone, s, 0.2f);
    r.phone.crashed();
    CHECK(r.line.call() == Line::Call::ringing); // the call is the line's, not lost with the screen
    r.line.hang_up();

    Rig none(f, false);
    Screen quiet{none.phone};
    CHECK(!quiet.has("Call") && quiet.has("No phone line"));
    none.phone.type("555");
    quiet.named();
    s.area = {0, 0, 300, 316};
    s.wait(1); // the heading slides back after the screen was lost
    CHECK(s.tap("Dial"));
    s.named();
}
void test_messages(ui::Font& f) {
    Rig r(f);
    Screen s{r.messages};
    std::string arrived;
    int changes = 0;
    r.messages.arrived = [&](const std::string& who, const std::string& body) { arrived = who + ": " + body; };
    r.messages.changed = [&] { ++changes; };
    r.messages.add("555-0101", "Reached.", false, "22:41", true);
    r.messages.add("555-0102", "Photos?", false, "21:15", true);
    CHECK(r.messages.unread() == 2 && r.messages.threads() == 2);
    CHECK(s.has("Meera, 1 new") && s.tap("Meera") && r.messages.unread() == 1 && changes > 0);
    s.named();
    CHECK(s.tap("Message field") && s.tap("h") && s.tap("i"));
    CHECK(r.messages.draft() == "hi");
    r.messages.backspace();
    r.messages.type("ello");
    CHECK(r.messages.draft() == "hello");
    s.named();
    CHECK(s.tap("Send") && r.messages.messages("555-0101") == 2 && r.messages.draft().empty());
    r.run(r.messages, s, preview::PracticeLine::kReplies + 0.5f);
    CHECK(r.messages.messages("555-0101") == 3 && arrived.empty()); // read as it came: it is on the screen
    CHECK(s.tap("Send") && r.messages.messages("555-0101") == 3);   // nothing to send
    CHECK(r.messages.back() && r.messages.back() && !r.messages.back()); // keyboard, thread, out
    r.line.deliver("555-0103", "Call me");
    r.run(r.messages, s, 0.2f);
    CHECK(arrived == "Dad: Call me" && r.messages.unread() == 2);
    CHECK(r.messages.latest(5).front().who == "Dad" && r.messages.latest(1).size() == 1);
    // A thread left open but off the screen does not swallow what comes in.
    CHECK(s.tap("Dad"));
    for (int i = 0; i < 40; ++i) r.messages.advance(0.1f);
    arrived.clear();
    r.line.deliver("555-0103", "Are you there?");
    r.line.advance(0.1f);
    r.messages.advance(0.1f);
    CHECK(!arrived.empty());
    CHECK(r.messages.back());
    CHECK(s.tap("New message") && s.tap("Arjun") && s.has("Message field"));
    CHECK(r.messages.back() && s.tap("New message"));
    r.messages.type("555-0199");
    CHECK(s.tap("Start writing") && s.has("Message field"));
    r.messages.type("x");
    r.messages.type("\n");
    CHECK(r.messages.messages("555-0199") == 1 && r.messages.threads() == 4);
    CHECK(r.messages.back() && s.has("Dad") && s.has("Arjun"));
    r.policy.set(2, Permission::contacts, false);
    CHECK(!s.has("Meera") && !s.has("Dad") && !s.has("Arjun"));
    for (const auto& l : r.messages.latest(5)) CHECK(l.who.starts_with("555-"));
    CHECK(s.tap("New message") && !s.has("Arjun") && r.messages.back());
    r.policy.set(2, Permission::contacts, true);
    CHECK(s.has("555-0199") && s.tap("Dad")); // never a contact, so it keeps its number
    for (int i = 0; i < 700; ++i) r.messages.type("a");
    CHECK(r.messages.draft().size() == Messages::kMaxText);
    r.messages.crashed();
    CHECK(r.messages.threads() == 4);
    for (int i = 0; i < 700; ++i) r.messages.add("555-0101", "again", false, "1:00");
    CHECK(r.messages.messages("555-0101") == Messages::kMaxMessages);
    for (int i = 0; i < 200; ++i) r.messages.add(std::to_string(1000 + i), "hello", false, "1:00");
    CHECK(r.messages.threads() == Messages::kMaxThreads);
    r.messages.add(std::string(300, '9'), std::string(5000, 'b'), false, "1:00");
    CHECK(r.messages.latest(1).front().body.size() <= Messages::kMaxText);
    s.area = {0, 0, 300, 316};
    s.named();

    Rig none(f, false);
    none.messages.add("555-0101", "Old", false, "1:00");
    Screen quiet{none.messages};
    CHECK(!quiet.has("New message") && quiet.tap("Meera") && !quiet.has("Message field") && !quiet.has("Send"));
}
void test_monkey(ui::Font& f) {
    Rig r(f);
    r.messages.add("555-0101", "Hello", false, "1:00", true);
    r.phone.record("555-0102", Phone::Kind::in, "1:00");
    poke(f, r.device, r.phone, 1500);
    r.line.ring("555-0103");
    r.phone.advance(0.1f);
    poke(f, r.device, r.phone, 600);
    poke(f, r.device, r.messages, 2000);
}
} // namespace
int main(int argc, char** argv) {
    const auto bytes = read_bytes(argc > 1 ? argv[1] : "third_party/sofia-sans/SofiaSans.ttf");
    const auto font = ui::Font::open(bytes);
    if (!font) { std::printf("FAIL no font\n"); return 1; }
    test_phone(*font);
    test_messages(*font);
    test_monkey(*font);
    if (failures == 0) std::printf("PASS  phone and messages\n");
    return failures == 0 ? 0 : 1;
}
