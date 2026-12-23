// Made-up content for trying the Start screen on a PC.
#pragma once
#include "parama/start/shell.hpp"
namespace preview {
enum { kPhone = 1, kMessages, kCalendar, kFiles, kCalculator, kNotes, kBrowser, kSettings, kPhotos, kClock, kCamera, kHabits };
std::vector<parama::start::App> sample_apps();
void sample_layout(parama::start::Shell& shell);
} // namespace preview
