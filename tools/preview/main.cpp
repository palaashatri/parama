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
#include "sample.hpp"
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
void set_clock(Shell& s, float hour, const char* date) {
    char text[8];
    const int minutes = static_cast<int>(hour * 60) % (24 * 60);
    std::snprintf(text, sizeof text, "%02d:%02d", minutes / 60, minutes % 60);
    s.set_time(hour, text, date);
}
// ---- the tour: what a finger does, and when
struct Finger { float at; enum { down, move, up, key, back, home, lock, hour, scene } what; float x, y, seconds; const char* text; };
constexpr Finger kTour[] = {
    {1.3f, Finger::down, 200, 720, 0, ""}, {1.3f, Finger::move, 205, 260, 0.32f, ""}, {1.64f, Finger::up, 0, 0, 0, ""},      // unlock
    {6.4f, Finger::down, 210, 640, 0, ""}, {6.4f, Finger::move, 208, 250, 0.35f, ""}, {6.78f, Finger::up, 0, 0, 0, ""},      // scroll
    {8.4f, Finger::down, 190, 300, 0, ""}, {8.4f, Finger::move, 195, 640, 0.25f, ""}, {8.67f, Finger::up, 0, 0, 0, ""},
    {10.0f, Finger::down, 290, 500, 0, ""}, {10.55f, Finger::move, 290, 500, 0.1f, ""},                                      // hold Notes, carry it
    {10.8f, Finger::move, 105, 330, 0.8f, ""}, {12.3f, Finger::move, 290, 330, 0.6f, ""}, {13.3f, Finger::move, 100, 330, 0.5f, ""}, {14.2f, Finger::up, 0, 0, 0, ""},
    {14.9f, Finger::down, 186, 408, 0, ""}, {14.98f, Finger::up, 0, 0, 0, ""},                                              // resize it
    {15.9f, Finger::down, 95, 320, 0, ""}, {15.98f, Finger::up, 0, 0, 0, ""},
    {16.8f, Finger::down, 372, 575, 0, ""}, {16.88f, Finger::up, 0, 0, 0, ""}, {17.6f, Finger::back, 0, 0, 0, ""},
    {18.0f, Finger::hour, 0, 21.2f, 3.4f, ""},                                                                               // dusk to night
    {21.6f, Finger::down, 340, 560, 0, ""}, {21.6f, Finger::move, 60, 552, 0.28f, ""}, {21.9f, Finger::up, 0, 0, 0, ""},     // app list
    {23.3f, Finger::down, 200, 620, 0, ""}, {23.3f, Finger::move, 200, 330, 0.3f, ""}, {23.63f, Finger::up, 0, 0, 0, ""},
    {25.0f, Finger::down, 42, 0, 0, "Letters"}, {25.08f, Finger::up, 0, 0, 0, ""},                                          // jump to a letter
    {26.2f, Finger::down, 0, 0, 0, "Jump to C"}, {26.28f, Finger::up, 0, 0, 0, ""},
    {27.5f, Finger::key, 0, 0, 0, "n"}, {27.8f, Finger::key, 0, 0, 0, "o"},                                                  // search
    {28.7f, Finger::down, 0, 0, 0, "Notes"}, {28.8f, Finger::up, 0, 0, 0, ""},                                              // open, close, home
    {30.6f, Finger::back, 0, 0, 0, ""}, {31.5f, Finger::home, 0, 0, 0, ""},
    {33.0f, Finger::down, 0, 0, 0, "Messages"}, {33.12f, Finger::up, 0, 0, 0, ""}, {34.9f, Finger::back, 0, 0, 0, ""},
    {36.0f, Finger::lock, 0, 0, 0, ""}, {38.4f, Finger::scene, 2, 0, 0, ""}, {42.0f, Finger::scene, 3, 0, 0, ""}, {45.6f, Finger::scene, 1, 0, 0, ""},  // other wallpapers
    {45.6f, Finger::hour, 0, 31.2f, 4.0f, ""},
    {51.0f, Finger::down, 200, 720, 0, ""}, {51.0f, Finger::move, 205, 260, 0.32f, ""}, {51.34f, Finger::up, 0, 0, 0, ""},
};
constexpr float kTourLength = 54;
int tour(Shell& s, float scale, int rate) {
    ui::Surface frame;
    std::vector<std::uint8_t> out;
    ui::Vec2 finger, from, to;
    float hour = 18.35f, hour_from = hour, hour_to = hour, move_start = -1, move_length = 0, hour_start = -1, hour_length = 0;
    set_clock(s, hour, "Wednesday, 23 December");
    std::size_t next = 0;
    for (int f = 0; f < static_cast<int>(kTourLength) * rate; ++f) {
        const float now = static_cast<float>(f) / static_cast<float>(rate);
        for (; next < std::size(kTour) && kTour[next].at <= now; ++next) {
            const Finger& e = kTour[next];
            switch (e.what) {
            case Finger::down: {
                finger = {e.x, e.y};
                if (*e.text) for (const Element& el : s.elements()) if (el.name.starts_with(e.text) && el.area.y > 90 && el.area.y < 760) { finger = el.area.centre(); break; }
                if (std::strcmp(e.text, "Letters") == 0) finger.x = 42;
                s.pointer_down(finger);
                break;
            }
            case Finger::move: from = finger; to = {e.x, e.y}; move_start = e.at; move_length = e.seconds; break;
            case Finger::up: if (move_start >= 0) { finger = to; s.pointer_move(finger); move_start = -1; } s.pointer_up(); break;
            case Finger::key: s.type(e.text); break;
            case Finger::back: s.back(); break;
            case Finger::home: s.home(); break;
            case Finger::lock: s.lock(); break;
            case Finger::scene: s.set_scene(static_cast<Scene>(static_cast<int>(e.x))); break;
            case Finger::hour: hour_from = hour; hour_to = e.y; hour_start = e.at; hour_length = e.seconds; break;
            }
        }
        if (move_start >= 0) {
            const float t = ui::clamp01((now - move_start) / move_length);
            finger = from + (to - from) * (move_length > 0.4f ? ui::ease_in_out(t) : t);
            s.pointer_move(finger);
            if (t >= 1) move_start = -1;
        }
        if (hour_start >= 0) { hour = ui::mix(hour_from, hour_to, ui::ease_in_out((now - hour_start) / hour_length)); set_clock(s, hour, "Wednesday, 23 December"); }
        s.advance(1.0f / static_cast<float>(rate));
        s.draw(frame, scale);
        out.clear();
        for (const std::uint32_t p : frame.pixels()) for (int shift : {16, 8, 0}) out.push_back(static_cast<std::uint8_t>(p >> shift));
        if (std::fwrite(out.data(), 1, out.size(), stdout) != out.size()) return 1;
    }
    return 0;
}
// Raw RGB, one frame, for the tours.
bool write_frame(const ui::Surface& frame, std::vector<std::uint8_t>& out) {
    out.clear();
    for (const std::uint32_t p : frame.pixels()) for (int shift : {16, 8, 0}) out.push_back(static_cast<std::uint8_t>(p >> shift));
    return std::fwrite(out.data(), 1, out.size(), stdout) == out.size();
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
    for (const char* c : {" ", "a", "n", "d", " ", "c", "h", "a", "r", "g", "e", "r"}) { desk.type(c); run(0.08f); }
    press("Start");
    for (const char* c : {"c", "a", "l", "c"}) { desk.type(c); run(0.2f); }
    desk.type("\n");
    run(0.8f);
    for (const char* key : {"7", "×", "6", "="}) press(key);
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
        preview::Sample sample;
        Shell shell;
        explicit Phone(ui::Font& f) : shell(f, preview::sample_apps(), kWidth, kHeight) {
            preview::sample_layout(shell);
            sample.install(shell.session());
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
        return ok ? 0 : 1;
    }
};
int window(ui::Font& font, Shell& s, float scale, float fixed_hour) {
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
                else if (k == SDLK_F5) s.lock();
                else if (k == SDLK_F6 && !wide) s.open_panel();
                else if (k == SDLK_F7 && !wide) s.open_switcher();
                else if (k == SDLK_F9) s.session().crash(preview::kNotes);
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
        if (wide) { desk->advance(passed); desk->draw(frame, scale); }
        else { s.advance(passed); s.draw(frame, scale); }
        SDL_UpdateTexture(tex, nullptr, frame.pixels().data(), frame.width() * 4);
        SDL_RenderCopy(ren, tex, nullptr, nullptr);
        SDL_RenderPresent(ren);
    }
    SDL_Quit();
    return 0;
}
} // namespace
int main(int argc, char** argv) {
    const char* font_path = "third_party/sofia-sans/SofiaSans.ttf";
    float scale = 1, hour = -1;
    int rate = 0;
    const char* boards = nullptr;
    bool monitor = false;
    std::string pin;
    for (int i = 1; i < argc; ++i) {
        const auto value = [&] { return i + 1 < argc ? argv[++i] : ""; };
        if (std::strcmp(argv[i], "--scale") == 0) scale = std::clamp(static_cast<float>(std::atof(value())), 0.5f, 4.0f);
        else if (std::strcmp(argv[i], "--font") == 0) font_path = value();
        else if (std::strcmp(argv[i], "--hour") == 0) hour = std::clamp(static_cast<float>(std::atof(value())), 0.0f, 23.99f);
        else if (std::strcmp(argv[i], "--boards") == 0) boards = value();
        else if (std::strcmp(argv[i], "--pin") == 0) pin = value();
        else if (std::strcmp(argv[i], "--tour") == 0) rate = std::clamp(std::atoi(value()), 1, 240);
        else if (std::strcmp(argv[i], "--desktop-tour") == 0) { rate = std::clamp(std::atoi(value()), 1, 240); monitor = true; }
        else {
            std::fprintf(stderr, "Usage: %s [--scale N] [--hour 0-24] [--font FILE] [--pin DIGITS] [--tour FRAMES_PER_SECOND] [--desktop-tour FRAMES_PER_SECOND] [--boards FOLDER]\n"
                                 "Mouse: tap, drag, hold. Type to search. Arrows and Enter: move and choose. Esc: back. Home: Start.\n"
                                 "F2: reduce motion. F3: next hour. F4: next wallpaper. F5: lock. F6: quick panel. F7: open apps. F8: phone or monitor. F9: stop Notes.\n", argv[0]);
            return 2;
        }
    }
    const std::vector<std::uint8_t> bytes = read_file(font_path);
    const auto font = ui::Font::open(bytes);
    if (!font) { std::fprintf(stderr, "Could not read the font %s; run this from the repository\n", font_path); return 1; }
    if (boards) return Boards{*font, boards, scale}.all();
    if (monitor) return desktop_tour(*font, scale, rate);
    preview::Sample sample; // the programs outlive the session
    Shell shell(*font, preview::sample_apps(), kWidth, kHeight);
    preview::sample_layout(shell);
    sample.install(shell.session());
    // The preview's PIN is only for trying the lock screen.
    policy::Guard guard([pin](std::string_view typed) { return typed == pin; });
    if (!pin.empty()) shell.set_guard(&guard, static_cast<std::uint32_t>(std::time(nullptr)));
    return rate > 0 ? tour(shell, scale, rate) : window(*font, shell, scale, hour);
}
