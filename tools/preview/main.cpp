// Runs the Start screen on a PC: in a window, or as a scripted tour written to
// standard output as raw RGB frames. SDL is used here and nowhere else.
#include <SDL.h>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <memory>
#include <string>
#include <vector>
#include "sample.hpp"
#include "tape_speaker.hpp"
using namespace parama;
using namespace parama::start;
namespace {
constexpr float kWidth = 390, kHeight = 844, kWide = 1440, kTall = 900;
std::vector<std::uint8_t> read_file(const char* path) {
    std::vector<std::uint8_t> bytes;
    if (std::FILE* f = std::fopen(path, "rb")) {
        std::uint8_t part[65536];
        for (std::size_t n; (n = std::fread(part, 1, sizeof part, f)) > 0;) bytes.insert(bytes.end(), part, part + n);
        std::fclose(f);
    }
    return bytes;
}
// The machine's own sound output, when it has one.
class SdlSpeaker final : public apps::Speaker {
public:
    SdlSpeaker() {
        if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) return;
        SDL_AudioSpec want{};
        want.freq = kRate;
        want.format = AUDIO_S16SYS;
        want.channels = 2;
        want.samples = 1024;
        device_ = SDL_OpenAudioDevice(nullptr, 0, &want, nullptr, 0);
        if (device_) SDL_PauseAudioDevice(device_, 0);
    }
    ~SdlSpeaker() {
        if (device_) SDL_CloseAudioDevice(device_);
        SDL_Quit();
    }
    SdlSpeaker(const SdlSpeaker&) = delete;
    SdlSpeaker& operator=(const SdlSpeaker&) = delete;
    bool open() const { return device_ != 0; }
    std::size_t queued() const override { return SDL_GetQueuedAudioSize(device_) / 4; }
    void queue(std::span<const std::int16_t> samples) override { SDL_QueueAudio(device_, samples.data(), static_cast<Uint32>(samples.size_bytes())); }
    void clear() override { SDL_ClearQueuedAudio(device_); }
private:
    SDL_AudioDeviceID device_ = 0;
};
void set_clock(Shell& s, float hour, const char* date) {
    char text[8];
    const int minutes = static_cast<int>(hour * 60) % (24 * 60);
    std::snprintf(text, sizeof text, "%02d:%02d", minutes / 60, minutes % 60);
    s.set_time(hour, text, date);
}
// Raw RGB, one frame, for the tours.
bool write_frame(const ui::Surface& frame, std::vector<std::uint8_t>& out) {
    out.clear();
    for (const std::uint32_t p : frame.pixels()) for (int shift : {16, 8, 0}) out.push_back(static_cast<std::uint8_t>(p >> shift));
    return std::fwrite(out.data(), 1, out.size(), stdout) == out.size();
}
// The phone: a walk through every screen, tapping things by their names.
int phone_tour(Shell& s, preview::Sample& sample, preview::TapeSpeaker& speaker, float scale, int rate) {
    ui::Surface frame;
    std::vector<std::uint8_t> out;
    float now = 0, hour = 18.35f;
    bool ok = true;
    const float step = 1.0f / static_cast<float>(rate);
    auto run = [&](float seconds) {
        for (const float end = now + seconds; now < end && ok; now += step) {
            sample.advance(step);
            speaker.play(step);
            s.advance(step);
            s.draw(frame, scale);
            ok = write_frame(frame, out);
        }
    };
    auto find = [&](std::string_view name) {
        for (const ui::Element& e : s.elements()) if (e.name.starts_with(name)) return e.area.centre();
        std::fprintf(stderr, "Nothing called %.*s on the screen\n", static_cast<int>(name.size()), name.data());
        ok = false;
        return ui::Vec2{-10, -10};
    };
    auto tap = [&](ui::Vec2 at) { s.pointer_down(at); run(0.1f); s.pointer_up(); run(1.0f); };
    auto press = [&](std::string_view name) { tap(find(name)); };
    auto hold = [&](ui::Vec2 at) { s.pointer_down(at); run(0.7f); };
    auto carry = [&](ui::Vec2 from, ui::Vec2 to, float seconds, bool quick = false) { // the finger is down at from
        for (float t = step; t < seconds + step; t += step) {
            const float along = ui::clamp01(t / seconds);
            s.pointer_move(from + (to - from) * (quick ? along : ui::ease_in_out(along)));
            run(step);
        }
    };
    auto swipe = [&](ui::Vec2 from, ui::Vec2 to) { s.pointer_down(from); carry(from, to, 0.3f, true); s.pointer_up(); run(1.0f); };
    auto evening = [&](float to, float seconds) {
        const float from = hour;
        for (float t = step; t < seconds + step; t += step) {
            hour = ui::mix(from, to, ui::ease_in_out(ui::clamp01(t / seconds)));
            set_clock(s, hour, "Wednesday, 23 December");
            run(step);
        }
    };
    set_clock(s, hour, "Wednesday, 23 December");
    run(1.2f);
    swipe({200, 720}, {205, 200}); // unlock
    run(4.0f);                     // the tiles take turns
    swipe({200, 700}, {200, 260});
    swipe({190, 300}, {195, 700});
    // Edit: hold Notes, carry it away and back, change its size.
    const ui::Vec2 notes = find("Notes");
    hold(notes);
    carry(notes, {105, 130}, 0.9f);
    run(0.5f);
    carry({105, 130}, notes, 0.8f);
    s.pointer_up();
    run(0.8f);
    press("Change size");
    press("Change size");
    press("Change size");
    press("Change size");
    s.back();
    run(0.8f);
    press("Messages");
    s.back();
    run(1.0f);
    // All apps: letters, sorting, search.
    press("All apps");
    press("Letters, B");
    press("Jump to N");
    press("Sort by recent");
    press("Sort by name");
    for (const char* c : {"l", "e", "a", "s", "e"}) { s.type(c); run(0.2f); }
    run(1.2f);
    s.back();
    run(0.4f);
    s.home();
    run(1.0f);
    // Apps.
    press("Calculator");
    for (const char* key : {"C", "4", "2", "×", "7", "="}) press(key);
    s.home();
    run(1.0f);
    press("Files");
    s.home();
    run(1.0f);
    press("Settings");
    press("Sound");
    s.back();
    run(0.5f);
    s.home();
    run(1.0f);
    // Messages: read, answer, and hear back. Up from the bottom is Start.
    auto home_swipe = [&] { swipe({195, 838}, {200, 560}); };
    auto find_app = [&](std::string_view name) {
        press("All apps");
        s.type(name);
        run(0.6f);
        press(name);
    };
    press("Messages");
    press("Meera");
    press("Message field");
    for (const char* c : {"o", "n", " ", "m", "y", " ", "w", "a", "y"}) { s.type(c); run(0.1f); }
    press("Send");
    run(preview::PracticeLine::kReplies + 0.5f);
    home_swipe();
    // A call.
    sample.line().ring("555-0101");
    run(2.0f);
    press("Answer");
    run(2.5f);
    press("End call");
    home_swipe();
    press("Calendar");
    press("24 December");
    press("Coming up");
    home_swipe();
    // Music plays on with the screen off.
    find_app("Music");
    press("Morning scales");
    run(2.0f);
    press("Now playing");
    run(2.0f);
    for (int i = 0; i < 4; ++i) { s.volume(-1); run(0.25f); }
    for (int i = 0; i < 4; ++i) { s.volume(1); run(0.25f); }
    home_swipe();
    s.power();
    run(2.5f);
    s.power();
    run(0.5f);
    swipe({200, 720}, {205, 200});
    find_app("Music");
    press("Pause");
    home_swipe();
    find_app("Videos");
    press("Sunrise");
    run(4.0f);
    home_swipe();
    find_app("Camera");
    run(1.0f);
    press("Take a photo");
    press("Photos");
    run(1.0f);
    home_swipe();
    s.session().crash(preview::kNotes); // a stopped app, and opening it again
    run(2.0f);
    press("Notes, stopped");
    s.home();
    run(1.0f);
    s.open_panel();
    run(2.0f);
    press("Bluetooth, off");
    s.back();
    run(1.0f);
    s.open_switcher();
    run(2.0f);
    s.back();
    run(0.8f);
    s.home();
    run(0.8f);
    // The lock screen and the four live wallpapers.
    s.lock();
    run(1.5f);
    for (const Scene scene : {Scene::hills, Scene::sea, Scene::lights, Scene::city}) {
        s.set_scene(scene);
        run(2.5f);
    }
    evening(31.2f, 4.0f);
    s.set_scene(Scene::picture);
    run(1.0f);
    return ok ? 0 : 1;
}
// The monitor: open windows, move and resize one, type, minimise, search.
int desktop_tour(ui::Font& font, float scale, int rate) {
    preview::Sample sample;
    Session session(preview::sample_apps());
    sample.install(session);
    parama::desktop::Desktop desk(font, session, kWide, kTall);
    preview::sample_desktop(desk);
    ui::Surface frame;
    std::vector<std::uint8_t> out;
    float now = 0;
    bool ok = true;
    auto run = [&](float seconds) {
        for (const float end = now + seconds; now < end && ok; now += 1.0f / static_cast<float>(rate)) {
            desk.advance(1.0f / static_cast<float>(rate));
            desk.draw(frame, scale);
            ok = write_frame(frame, out);
        }
    };
    auto click = [&](ui::Vec2 at) { desk.pointer_down(at); run(0.1f); desk.pointer_up(); run(0.6f); };
    auto press = [&](std::string_view name) {
        for (const ui::Element& e : desk.elements()) if (e.name == name) { click(e.area.centre()); return; }
        std::fprintf(stderr, "Nothing called %.*s on the screen\n", static_cast<int>(name.size()), name.data());
    };
    auto drag = [&](ui::Vec2 from, ui::Vec2 to) {
        desk.pointer_down(from);
        const int steps = rate * 4 / 5;
        for (int i = 1; i <= steps; ++i) {
            desk.pointer_move(from + (to - from) * ui::ease_in_out(static_cast<float>(i) / static_cast<float>(steps)));
            run(1.0f / static_cast<float>(rate));
        }
        desk.pointer_up();
        run(0.5f);
    };
    run(1.5f);
    press("Start");
    run(3.5f); // the tiles take turns
    press("Files tile");
    press("Start");
    press("Notes tile");
    for (const char* c : {"a", "n", "d", " ", "c", "h", "a", "r", "g", "e", "r"}) { desk.type(c); run(0.08f); }
    press("Start");
    for (const char* c : {"c", "a", "l", "c"}) { desk.type(c); run(0.2f); }
    desk.type("\n");
    run(0.8f);
    for (const char* key : {"C", "7", "×", "6", "="}) press(key);
    const ui::Rect calc = desk.frame(preview::kCalculator);
    drag({calc.x + 60, calc.y + 20}, {1160, 100});
    const ui::Rect files = desk.frame(preview::kFiles);
    drag({files.right() - 6, files.bottom() - 6}, {files.right() + 130, files.bottom() + 60});
    press("Maximise Files");
    run(0.5f);
    press("Restore Files");
    press("Minimise Files");
    press("Files, minimised");
    press("Close Calculator");
    run(1.5f);
    return ok ? 0 : 1;
}
// ---- pictures of each screen on the design boards
struct Boards {
    ui::Font& font;
    std::string folder;
    float scale;
    bool ok = true;
    struct Phone {
        preview::TapeSpeaker speaker;
        preview::Sample sample;
        Shell shell;
        explicit Phone(ui::Font& f) : shell(f, preview::sample_apps(), kWidth, kHeight) {
            preview::sample_layout(shell);
            sample.install(shell.session(), &speaker);
        }
        // Drawing as time passes, for what only runs while it is seen.
        void watch(float seconds) {
            ui::Surface unused;
            for (float t = 0; t < seconds; t += 1.0f / 30) { speaker.play(1.0f / 30); shell.advance(1.0f / 30); shell.draw(unused, 1); }
        }
        void wait(float seconds) { for (float t = 0; t < seconds; t += 1.0f / 60) shell.advance(1.0f / 60); }
        void tap(const char* name) {
            for (const Element& e : shell.elements()) {
                if (!e.name.starts_with(name)) continue;
                shell.pointer_down(e.area.centre()); wait(0.05f); shell.pointer_up(); wait(1.2f);
                return;
            }
            std::fprintf(stderr, "Nothing called %s on the screen\n", name);
        }
        void unlock() { shell.pointer_down({200, 700}); shell.pointer_move({200, 100}); shell.advance(1.0f / 60); shell.pointer_up(); wait(1.5f); }
        void find(const char* name) { tap("All apps"); shell.type(name); wait(0.3f); tap(name); }
    };
    void save(Shell& s, const char* name) {
        ui::Surface frame;
        s.draw(frame, scale);
        save(frame, name);
    }
    void save(const ui::Surface& frame, const char* name) {
        std::FILE* f = std::fopen((folder + "/" + name + ".ppm").c_str(), "wb");
        if (!f) { ok = false; return; }
        std::fprintf(f, "P6\n%d %d\n255\n", frame.width(), frame.height());
        for (const std::uint32_t p : frame.pixels()) for (int shift : {16, 8, 0}) std::fputc(static_cast<int>(p >> shift) & 255, f);
        ok = std::fclose(f) == 0 && ok;
    }
    template <typename Do> void shot(const char* name, Do steps) {
        Phone p(font);
        steps(p);
        p.wait(0.5f);
        save(p.shell, name);
    }
    template <typename Do> void desktop_shot(const char* name, Do steps) {
        preview::Sample sample;
        Session session(preview::sample_apps());
        sample.install(session);
        parama::desktop::Desktop desk(font, session, kWide, kTall);
        preview::sample_desktop(desk);
        preview::sample_windows(desk);
        steps(desk);
        for (float t = 0; t < 1.5f; t += 1.0f / 60) desk.advance(1.0f / 60);
        ui::Surface frame;
        desk.draw(frame, scale);
        save(frame, name);
    }
    int all() {
        desktop_shot("Desktop", [](parama::desktop::Desktop&) {});
        desktop_shot("DesktopStart", [](parama::desktop::Desktop& d) { d.set_menu(true); });
        shot("Lock", [](Phone&) {});
        shot("Main", [](Phone& p) { p.unlock(); });
        shot("Apps", [](Phone& p) { p.unlock(); p.tap("All apps"); });
        shot("Panel", [](Phone& p) { p.unlock(); p.shell.open_panel(); });
        shot("Switcher", [](Phone& p) {
            p.unlock();
            for (const char* app : {"Files", "Photos", "Notes"}) { p.tap(app); p.tap("Start"); }
            p.shell.open_switcher();
        });
        shot("Stopped", [](Phone& p) { p.unlock(); p.tap("Notes"); p.shell.session().crash(preview::kNotes); });
        shot("Settings", [](Phone& p) { p.unlock(); p.tap("Settings"); });
        shot("Access", [](Phone& p) {
            p.unlock(); p.tap("Settings");
            p.shell.pointer_down({200, 700}); p.shell.pointer_move({200, 200}); p.shell.advance(0.2f); p.shell.pointer_up(); p.wait(2);
            p.tap("What apps can use"); p.tap("Notes");
        });
        shot("Files", [](Phone& p) { p.unlock(); p.tap("Files"); });
        shot("Notes", [](Phone& p) { p.unlock(); p.tap("Notes"); });
        shot("Clock", [](Phone& p) { p.unlock(); p.find("Clock"); });
        shot("Calculator", [](Phone& p) { p.unlock(); p.tap("Calculator"); });
        shot("Photos", [](Phone& p) { p.unlock(); p.tap("Photos"); });
        shot("Messages", [](Phone& p) { p.unlock(); p.tap("Messages"); });
        shot("Conversation", [](Phone& p) { p.unlock(); p.tap("Messages"); p.tap("Meera"); p.tap("Message field"); p.shell.type("on my way"); });
        shot("Phone", [](Phone& p) { p.unlock(); p.tap("Phone"); });
        shot("Call", [](Phone& p) { p.unlock(); p.sample.line().ring("555-0101"); p.wait(1.5f); });
        shot("Calendar", [](Phone& p) { p.unlock(); p.tap("Calendar"); p.tap("24 December"); });
        shot("Music", [](Phone& p) { p.unlock(); p.find("Music"); p.tap("Morning scales"); p.watch(3); p.tap("Now playing"); });
        shot("Videos", [](Phone& p) { p.unlock(); p.find("Videos"); p.shell.session().program(preview::kVideos)->show("Sunrise"); p.watch(2); });
        shot("Camera", [](Phone& p) { p.unlock(); p.find("Camera"); p.watch(2); });
        return ok ? 0 : 1;
    }
};
int window(ui::Font& font, Shell& s, preview::Sample& sample, float scale, float fixed_hour) {
    if (SDL_Init(SDL_INIT_VIDEO) != 0) { std::fprintf(stderr, "No display: %s\n", SDL_GetError()); return 1; }
    SDL_Window* win = SDL_CreateWindow("PARAMA", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, static_cast<int>(kWidth * scale), static_cast<int>(kHeight * scale), 0);
    SDL_Renderer* ren = win ? SDL_CreateRenderer(win, -1, SDL_RENDERER_PRESENTVSYNC) : nullptr;
    SDL_Texture* tex = nullptr;
    // F8 gives the same session a monitor: the desktop shell, over the same apps.
    std::unique_ptr<parama::desktop::Desktop> desk;
    bool wide = false;
    auto resize = [&] {
        const int w = static_cast<int>((wide ? kWide : kWidth) * scale), h = static_cast<int>((wide ? kTall : kHeight) * scale);
        SDL_SetWindowSize(win, w, h);
        SDL_SetWindowPosition(win, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
        if (tex) SDL_DestroyTexture(tex);
        tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, w, h);
    };
    if (ren) resize();
    if (!tex) { std::fprintf(stderr, "Could not open the window: %s\n", SDL_GetError()); SDL_Quit(); return 1; }
    ui::Surface frame;
    bool running = true, reduced = false;
    int scene = 0;
    auto last = std::chrono::steady_clock::now();
    auto point = [scale](int x, int y) { return ui::Vec2{static_cast<float>(x) / scale, static_cast<float>(y) / scale}; };
    // Both shells take the same touches and keys.
    auto send = [&](auto&& to) { if (wide) to(*desk); else to(s); };
    while (running) {
        const std::time_t t = std::time(nullptr);
        const std::tm* local = std::localtime(&t);
        char date[40];
        std::strftime(date, sizeof date, "%A, %d %B", local);
        s.device().year = local->tm_year + 1900;
        s.device().month = local->tm_mon + 1;
        s.device().day = local->tm_mday;
        set_clock(s, fixed_hour >= 0 ? fixed_hour : static_cast<float>(local->tm_hour) + static_cast<float>(local->tm_min) / 60 + 0.001f, date);
        SDL_Event e;
        const float wait = wide ? desk->next_frame_in() : s.next_frame_in();
        if (wait > 0) SDL_WaitEventTimeout(nullptr, static_cast<int>(std::min(wait, 1.0f) * 1000));
        while (SDL_PollEvent(&e)) {
            switch (e.type) {
            case SDL_QUIT: running = false; break;
            case SDL_MOUSEBUTTONDOWN: if (e.button.button == SDL_BUTTON_LEFT) send([&](auto& to) { to.pointer_down(point(e.button.x, e.button.y)); }); break;
            case SDL_MOUSEMOTION: if (e.motion.state & SDL_BUTTON_LMASK) send([&](auto& to) { to.pointer_move(point(e.motion.x, e.motion.y)); }); break;
            case SDL_MOUSEBUTTONUP: if (e.button.button == SDL_BUTTON_LEFT) send([](auto& to) { to.pointer_up(); }); break;
            case SDL_WINDOWEVENT: if (e.window.event == SDL_WINDOWEVENT_FOCUS_LOST) send([](auto& to) { to.pointer_cancel(); }); break;
            case SDL_TEXTINPUT: send([&](auto& to) { to.type(e.text.text); }); break;
            case SDL_KEYDOWN: {
                const SDL_Keycode k = e.key.keysym.sym;
                if (k == SDLK_ESCAPE) send([](auto& to) { to.back(); });
                else if (k == SDLK_BACKSPACE) send([](auto& to) { to.backspace(); });
                else if (k == SDLK_UP) send([](auto& to) { to.key(Key::up); });
                else if (k == SDLK_DOWN) send([](auto& to) { to.key(Key::down); });
                else if (k == SDLK_LEFT) send([](auto& to) { to.key(Key::left); });
                else if (k == SDLK_RIGHT) send([](auto& to) { to.key(Key::right); });
                else if (k == SDLK_RETURN) { if (wide && desk->menu()) desk->key(Key::enter); else send([](auto& to) { to.key(Key::enter); }); }
                else if (k == SDLK_HOME) { if (wide) desk->set_menu(!desk->menu()); else s.home(); }
                else if (k == SDLK_F2) s.set_reduce_motion(reduced = !reduced);
                else if (k == SDLK_F3) fixed_hour = (fixed_hour < 0 ? 18 : fixed_hour) + 1 >= 24 ? 0 : (fixed_hour < 0 ? 18 : fixed_hour) + 1;
                else if (k == SDLK_F4) s.set_scene(static_cast<Scene>(scene = (scene + 1) % kScenes));
                else if (k == SDLK_F5) s.power();
                else if (k == SDLK_PAGEUP) s.volume(1);
                else if (k == SDLK_PAGEDOWN) s.volume(-1);
                else if (k == SDLK_F6 && !wide) s.open_panel();
                else if (k == SDLK_F7 && !wide) s.open_switcher();
                else if (k == SDLK_F9) s.session().crash(preview::kNotes);
                else if (k == SDLK_F10) sample.line().ring("555-0101");
                else if (k == SDLK_F11) sample.line().deliver("555-0102", "Are you there?");
                else if (k == SDLK_F8) {
                    send([](auto& to) { to.pointer_cancel(); });
                    wide = !wide;
                    if (wide) {
                        if (!desk) {
                            desk = std::make_unique<parama::desktop::Desktop>(font, s.session(), kWide, kTall);
                            preview::sample_desktop(*desk);
                        }
                        desk->adopt();
                    }
                    resize();
                    if (!tex) running = false;
                }
                break;
            }
            default: break;
            }
        }
        if (!running) break;
        const auto now = std::chrono::steady_clock::now();
        const float passed = std::chrono::duration<float>(now - last).count();
        last = now;
        sample.advance(passed);
        if (wide) { desk->advance(passed); desk->draw(frame, scale); }
        else { s.advance(passed); s.draw(frame, scale); }
        SDL_UpdateTexture(tex, nullptr, frame.pixels().data(), frame.width() * 4);
        SDL_RenderCopy(ren, tex, nullptr, nullptr);
        SDL_RenderPresent(ren);
    }
    return 0; // the speaker shuts SDL down
}
} // namespace
int main(int argc, char** argv) {
    const char* font_path = "third_party/sofia-sans/SofiaSans.ttf";
    float scale = 1, hour = -1;
    int rate = 0;
    const char* boards = nullptr;
    bool monitor = false;
    std::string pin;
    const char* audio = nullptr;
    std::vector<std::string> music, videos;
    for (int i = 1; i < argc; ++i) {
        const auto value = [&] { return i + 1 < argc ? argv[++i] : ""; };
        if (std::strcmp(argv[i], "--scale") == 0) scale = std::clamp(static_cast<float>(std::atof(value())), 0.5f, 4.0f);
        else if (std::strcmp(argv[i], "--font") == 0) font_path = value();
        else if (std::strcmp(argv[i], "--hour") == 0) hour = std::clamp(static_cast<float>(std::atof(value())), 0.0f, 23.99f);
        else if (std::strcmp(argv[i], "--boards") == 0) boards = value();
        else if (std::strcmp(argv[i], "--pin") == 0) pin = value();
        else if (std::strcmp(argv[i], "--audio") == 0) audio = value();
        else if (std::strcmp(argv[i], "--music") == 0) music.emplace_back(value());
        else if (std::strcmp(argv[i], "--video") == 0) videos.emplace_back(value());
        else if (std::strcmp(argv[i], "--tour") == 0) rate = std::clamp(std::atoi(value()), 1, 240);
        else if (std::strcmp(argv[i], "--desktop-tour") == 0) { rate = std::clamp(std::atoi(value()), 1, 240); monitor = true; }
        else {
            std::fprintf(stderr, "Usage: %s [--scale N] [--hour 0-24] [--font FILE] [--pin DIGITS] [--tour FRAMES_PER_SECOND] [--desktop-tour FRAMES_PER_SECOND] [--boards FOLDER]\n"
                                 "       [--music FILE.wav] [--video FILE.y4m] (each may be given again) [--audio FILE.raw] (with --tour: what was heard)\n"
                                 "Mouse: tap, drag, hold. Type to search. Arrows and Enter: move and choose. Esc: back. Home: Start.\n"
                                 "F2: reduce motion. F3: next hour. F4: next wallpaper. F5: power. Page Up/Down: volume. F6: quick panel. F7: open apps. F8: phone or monitor. F9: stop Notes. F10: a call comes in. F11: a text comes in.\n", argv[0]);
            return 2;
        }
    }
    const std::vector<std::uint8_t> bytes = read_file(font_path);
    const auto font = ui::Font::open(bytes);
    if (!font) { std::fprintf(stderr, "Could not read the font %s; run this from the repository\n", font_path); return 1; }
    if (boards) return Boards{*font, boards, scale}.all();
    if (monitor) return desktop_tour(*font, scale, rate);
    preview::TapeSpeaker tape;
    tape.keep = audio != nullptr;
    std::unique_ptr<SdlSpeaker> speaker;
    if (rate == 0) speaker = std::make_unique<SdlSpeaker>();
    apps::Speaker* output = rate > 0 ? static_cast<apps::Speaker*>(&tape) : speaker->open() ? speaker.get() : nullptr;
    preview::Sample sample; // the programs outlive the session
    Shell shell(*font, preview::sample_apps(), kWidth, kHeight);
    preview::sample_layout(shell);
    sample.install(shell.session(), output);
    const auto title = [](const std::string& path) {
        const std::string name = path.substr(path.find_last_of('/') + 1);
        return name.substr(0, name.find_last_of('.'));
    };
    for (const std::string& path : music)
        if (!sample.music().add(title(path), "", read_file(path.c_str()))) { std::fprintf(stderr, "Not a WAV file Music can play: %s\n", path.c_str()); return 2; }
    for (const std::string& path : videos)
        if (!sample.videos().add(title(path), read_file(path.c_str()))) { std::fprintf(stderr, "Not a Y4M file Videos can play: %s\n", path.c_str()); return 2; }
    // The preview's PIN is only for trying the lock screen.
    policy::Guard guard([pin](std::string_view typed) { return typed == pin; });
    if (!pin.empty()) shell.set_guard(&guard, static_cast<std::uint32_t>(std::time(nullptr)));
    if (rate == 0) return window(*font, shell, sample, scale, hour);
    const int result = phone_tour(shell, sample, tape, scale, rate);
    if (audio) {
        std::FILE* f = std::fopen(audio, "wb");
        const bool written = f && std::fwrite(tape.tape().data(), 2, tape.tape().size(), f) == tape.tape().size();
        if (!f || std::fclose(f) != 0 || !written) return 1;
    }
    return result;
}
