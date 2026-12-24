// Music and Videos: the file readers against good, broken and random input, and
// the two apps driven by what is on their screens.
#include "screen.hpp"
#include <algorithm>
#include <cstring>
#include <random>
#include "media_files.hpp"
#include "parama/apps/media.hpp"
using namespace parama;
using namespace parama::apps;
namespace {
struct Taken final : Speaker {
    std::vector<std::int16_t> all;
    std::size_t waiting = 0, cleared = 0;
    std::size_t queued() const override { return waiting; }
    void queue(std::span<const std::int16_t> stereo) override { all.insert(all.end(), stereo.begin(), stereo.end()); waiting += stereo.size() / 2; }
    void clear() override { waiting = 0; ++cleared; }
    void hear(float seconds) { waiting -= std::min(waiting, static_cast<std::size_t>(seconds * kRate)); }
    int loudest(std::size_t from = 0) const {
        int most = 0;
        for (std::size_t i = from; i < all.size(); ++i) most = std::max(most, std::abs(static_cast<int>(all[i])));
        return most;
    }
};
void run(ui::Page& page, Taken& speaker, float seconds) {
    for (float t = 0; t < seconds; t += 0.02f) { speaker.hear(0.02f); page.advance(0.02f); }
}
void test_wav() {
    const std::vector<std::uint8_t> good = preview::wav(22050, 1, std::vector<std::int16_t>(22050, 1000));
    const auto sound = read_wav(good);
    CHECK(sound && sound->rate == 22050 && sound->channels == 1 && sound->frames() == 22050 && sound->samples[7] == 1000);
    for (std::size_t n = 0; n < 60; ++n) CHECK(!read_wav(std::span<const std::uint8_t>(good).first(n)) || n >= 44);
    auto spoilt = [&](std::size_t at, std::uint32_t value, int bytes) {
        std::vector<std::uint8_t> copy = good;
        for (int i = 0; i < bytes; ++i) copy[at + static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(value >> (8 * i));
        return read_wav(copy);
    };
    CHECK(!spoilt(0, 0, 4));            // not RIFF
    CHECK(!spoilt(20, 3, 2));           // not plain samples
    CHECK(!spoilt(22, 0, 2));           // no channels
    CHECK(!spoilt(22, 9, 2));
    CHECK(!spoilt(24, 0, 4));           // no rate
    CHECK(!spoilt(24, 4000000, 4));
    CHECK(!spoilt(34, 8, 2));           // 8-bit
    CHECK(!spoilt(16, 0xffffffffu, 4)); // a part longer than the file
    spoilt(40, 0xffffffffu, 4);         // samples cut short are dropped, never read past
    const auto odd = spoilt(40, 5, 4);
    CHECK(!odd || odd->samples.size() == 2);
    std::mt19937 random(3);
    for (int round = 0; round < 20000; ++round) {
        std::vector<std::uint8_t> copy(good.begin(), good.begin() + 44 + static_cast<std::ptrdiff_t>(random() % 40));
        for (int i = static_cast<int>(random() % 6); i >= 0; --i) copy[random() % copy.size()] = static_cast<std::uint8_t>(random());
        const auto read = read_wav(copy);
        if (read) CHECK(read->channels >= 1 && read->channels <= 2 && read->samples.size() <= copy.size() / 2);
    }
}
void test_y4m() {
    const std::vector<std::uint8_t> good = preview::y4m(32, 24, 10, 15);
    const auto movie = read_y4m(good);
    CHECK(movie && movie->width == 32 && movie->height == 24 && movie->frames.size() == 15 && movie->rate == 10);
    ui::Surface picture;
    movie->draw(0, picture);
    CHECK(picture.width() == 32 && picture.height() == 24 && (picture.row(0)[0] >> 24) == 0xff);
    movie->draw(999, picture); // past the end shows the last
    CHECK(picture.width() == 32);
    CHECK(!read_y4m(std::span<const std::uint8_t>(good).first(20)));
    const auto part = read_y4m(std::span<const std::uint8_t>(good).first(good.size() - 100));
    CHECK(part && part->frames.size() == 14); // a frame cut short is left out
    auto header = [](const char* text) {
        std::vector<std::uint8_t> bytes(text, text + std::strlen(text));
        bytes.resize(bytes.size() + 4000, 128);
        return read_y4m(bytes).has_value();
    };
    CHECK(!header("YUV4MPEG2 W0 H24 F10:1\nFRAME\n"));
    CHECK(!header("YUV4MPEG2 W99999999 H24 F10:1\nFRAME\n"));
    CHECK(!header("YUV4MPEG2 W32 H24 F0:1\nFRAME\n"));
    CHECK(!header("YUV4MPEG2 W32 H24 F10:0\nFRAME\n"));
    CHECK(!header("YUV4MPEG2 W32 H24 F10:1 C444\nFRAME\n"));
    CHECK(!header("YUV4MPEG2 W33 H24 F10:1\nFRAME\n")); // 4:2:0 needs even sides
    CHECK(!header("YUV4MPEG2 H24 F10:1\nFRAME\n"));
    CHECK(header("YUV4MPEG2 W32 H24 F30000:1001 Ip A1:1 C420jpeg\nFRAME\n"));
    std::mt19937 random(4);
    const std::vector<std::uint8_t> little = preview::y4m(16, 16, 5, 2);
    for (int round = 0; round < 20000; ++round) {
        std::vector<std::uint8_t> copy(little.begin(), little.begin() + static_cast<std::ptrdiff_t>(random() % little.size()));
        if (copy.empty()) continue;
        for (int i = static_cast<int>(random() % 6); i >= 0; --i) copy[random() % std::min<std::size_t>(copy.size(), 60)] = static_cast<std::uint8_t>(random());
        const auto read = read_y4m(copy);
        if (read) { CHECK(read->width <= kMaxMovieSide && read->height <= kMaxMovieSide && !read->frames.empty()); read->draw(0, picture); }
    }
}
void test_music(ui::Font& f) {
    ui::Device device;
    Taken speaker;
    Music music(&speaker);
    music.attach(f, device);
    CHECK(music.add("First", "Someone", preview::wav(22050, 1, std::vector<std::int16_t>(22050 * 2, 8000))));
    CHECK(music.add("Second", "Someone", preview::wav(44100, 2, std::vector<std::int16_t>(44100 * 4, -8000))));
    CHECK(!music.add("Broken", "Nobody", std::vector<std::uint8_t>(200, 7)) && music.count() == 2);
    Screen s{music};
    CHECK(!music.playing() && speaker.all.empty());
    CHECK(s.tap("First") && music.playing() && device.sounding);
    s.named();
    run(music, speaker, 1);
    CHECK(speaker.loudest() > 2000 && std::fabs(music.position() - 1.0f) < 0.15f);
    CHECK(speaker.waiting <= Music::kAhead + 4096); // never far ahead of what is heard
    CHECK(s.tap("Pause") && !music.playing() && !device.sounding && speaker.cleared > 0);
    const float at = music.position();
    run(music, speaker, 1);
    CHECK(music.position() == at);
    device.media_volume = 0;
    CHECK(s.tap("Play"));
    const std::size_t from = speaker.all.size() - speaker.waiting * 2;
    speaker.waiting = 0;
    run(music, speaker, 0.3f);
    CHECK(speaker.loudest(from + Music::kAhead * 4) == 0); // silent at volume 0
    device.media_volume = 15;
    run(music, speaker, 2);
    CHECK(music.current() == 1 && music.playing()); // on to the next by itself
    CHECK(s.tap("Previous") && music.current() == 0);
    CHECK(s.tap("Next") && music.current() == 1);
    run(music, speaker, 3);
    CHECK(!music.playing() && !device.sounding); // and stops after the last
    CHECK(s.tap("Now playing") && s.tap("Play") && s.tap("Seek to 50%"));
    CHECK(music.position() > 0.3f);
    s.named();
    CHECK(music.contents().size() == 2);
    music.show("First");
    CHECK(music.current() == 0);
    music.play(1);
    music.crashed();
    CHECK(!music.playing() && !device.sounding && speaker.waiting == 0);
    s.area = {0, 0, 320, 316};
    s.named();
    Music mute(nullptr); // a machine with no sound
    mute.attach(f, device);
    mute.add("First", "Someone", preview::wav(8000, 1, std::vector<std::int16_t>(800, 1)));
    Screen quiet{mute};
    CHECK(!quiet.has("Play") && !quiet.has("Next"));
    mute.play(0);
    CHECK(!mute.playing());
}
void test_videos(ui::Font& f) {
    ui::Device device;
    Videos videos;
    videos.attach(f, device);
    CHECK(videos.add("Sunrise", preview::y4m(64, 48, 10, 30)));
    CHECK(!videos.add("Broken", std::vector<std::uint8_t>(100, 9)) && videos.count() == 1);
    Screen s{videos};
    CHECK(s.tap("Sunrise") && videos.watching() == 0 && videos.playing());
    auto watch = [&](float seconds) { for (float t = 0; t < seconds; t += 0.05f) { videos.advance(0.05f); s.draw(); } };
    const std::size_t first = videos.frame();
    watch(1);
    CHECK(videos.frame() >= first + 8 && videos.next_change() <= 0.11f);
    s.named();
    CHECK(s.tap("Pause") && !videos.playing() && std::isinf(videos.next_change()));
    const std::size_t held = videos.frame();
    watch(1);
    CHECK(videos.frame() == held);
    CHECK(s.tap("Seek to 0%") && videos.frame() == 0);
    CHECK(s.tap("Play"));
    watch(5);
    CHECK(!videos.playing() && videos.frame() == 29); // stops at the end
    CHECK(s.tap("Play") && videos.frame() < 10);      // and starts again
    for (int i = 0; i < 20; ++i) videos.advance(0.1f); // no longer on the screen
    CHECK(!videos.playing());
    s.area = {0, 0, 320, 316};
    s.named();
    CHECK(videos.back() && videos.watching() == -1 && !videos.back());
}
void test_monkey(ui::Font& f) {
    ui::Device device;
    Taken speaker;
    Music music(&speaker);
    Videos videos;
    music.add("A", "B", preview::wav(8000, 1, std::vector<std::int16_t>(4000, 1)));
    videos.add("C", preview::y4m(32, 32, 10, 5));
    for (ui::Page* page : std::initializer_list<ui::Page*>{&music, &videos}) poke(f, device, *page, 1500);
}
} // namespace
int main(int argc, char** argv) {
    const auto bytes = read_bytes(argc > 1 ? argv[1] : "third_party/sofia-sans/SofiaSans.ttf");
    const auto font = ui::Font::open(bytes);
    if (!font) { std::printf("FAIL no font\n"); return 1; }
    test_wav();
    test_y4m();
    test_music(*font);
    test_videos(*font);
    test_monkey(*font);
    if (failures == 0) std::printf("PASS  music and videos\n");
    return failures == 0 ? 0 : 1;
}
