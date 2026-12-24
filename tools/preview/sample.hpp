// Made-up content for trying the shells on a PC: the apps and messages on the
// design boards.
#pragma once
#include <memory>
#include "parama/desktop/desktop.hpp"
#include "parama/start/shell.hpp"
namespace preview {
enum { kPhone = 1, kMessages, kCalendar, kFiles, kCalculator, kNotes, kBrowser, kSettings, kPhotos, kClock, kCamera, kHabits };
std::vector<parama::start::App> sample_apps();
// The programs behind the sample apps, what they have to say and what each may
// reach. It must live as long as the session it is installed in.
class Sample {
public:
    void install(parama::start::Session& session);
    const parama::apps::Notes& notes() const { return *notes_; }
    const parama::apps::Calculator& calculator() const { return *calculator_; }
private:
    std::unique_ptr<parama::apps::Settings> settings_;
    std::unique_ptr<parama::apps::Files> files_;
    std::unique_ptr<parama::apps::Notes> notes_;
    std::unique_ptr<parama::apps::Clock> clock_;
    std::unique_ptr<parama::apps::Calculator> calculator_;
    std::unique_ptr<parama::apps::Photos> photos_;
};
void sample_layout(parama::start::Shell& shell);
void sample_desktop(parama::desktop::Desktop& desktop); // the tiles in its Start menu
void sample_windows(parama::desktop::Desktop& desktop); // the windows on the design board
} // namespace preview
