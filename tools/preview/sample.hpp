// Made-up content for trying the shells on a PC: the apps and messages on the
// design boards.
#pragma once
#include <memory>
#include "parama/apps/comms.hpp"
#include "parama/apps/media.hpp"
#include "parama/apps/organiser.hpp"
#include "parama/desktop/desktop.hpp"
#include "parama/start/shell.hpp"
#include "practice_line.hpp"
#include "test_scene.hpp"
namespace preview {
enum { kPhone = 1, kMessages, kCalendar, kFiles, kCalculator, kNotes, kBrowser, kSettings, kPhotos, kClock, kCamera, kHabits, kMusic, kVideos };
std::vector<parama::start::App> sample_apps();
// The programs behind the sample apps, what they have to say and what each may
// reach. It must live as long as the session it is installed in.
class Sample {
public:
    // Without a speaker, Music says there is no sound output.
    void install(parama::start::Session& session, parama::apps::Speaker* speaker = nullptr);
    void advance(float seconds) { line_.advance(seconds); } // the practice line's clock
    PracticeLine& line() { return line_; }
    parama::apps::Phone& phone() { return *phone_; }
    parama::apps::Messages& messages() { return *messages_; }
    parama::apps::Calendar& calendar() { return *calendar_; }
    parama::apps::Camera& camera() { return *camera_; }
    parama::apps::Music& music() { return *music_; }
    parama::apps::Videos& videos() { return *videos_; }
    parama::apps::Photos& photos() { return *photos_; }
    const parama::apps::Notes& notes() const { return *notes_; }
    const parama::apps::Calculator& calculator() const { return *calculator_; }
private:
    void connect(parama::start::Session& session);
    std::unique_ptr<parama::apps::Settings> settings_;
    std::unique_ptr<parama::apps::Files> files_;
    std::unique_ptr<parama::apps::Notes> notes_;
    std::unique_ptr<parama::apps::Clock> clock_;
    std::unique_ptr<parama::apps::Calculator> calculator_;
    std::unique_ptr<parama::apps::Photos> photos_;
    PracticeLine line_;
    TestScene scene_;
    parama::apps::Contacts contacts_;
    std::unique_ptr<parama::apps::Phone> phone_;
    std::unique_ptr<parama::apps::Messages> messages_;
    std::unique_ptr<parama::apps::Calendar> calendar_;
    std::unique_ptr<parama::apps::Camera> camera_;
    std::unique_ptr<parama::apps::Music> music_;
    std::unique_ptr<parama::apps::Videos> videos_;
};
void sample_layout(parama::start::Shell& shell);
void sample_desktop(parama::desktop::Desktop& desktop); // the tiles in its Start menu
void sample_windows(parama::desktop::Desktop& desktop); // the windows on the design board
} // namespace preview
