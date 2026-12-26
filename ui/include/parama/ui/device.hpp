// The state both shells and every app show: what Settings and the quick panel
// change. On a PC nothing here reaches any hardware.
#pragma once
#include <string>
#include "parama/ui/geometry.hpp"
namespace parama::ui {
struct Device {
    bool wifi = true, bluetooth = false, flight = false, rotate = true;
    float brightness = 0.6f;
    int ringer = 7, alarm_volume = 9, media_volume = 8, battery = 84; // volumes 0..15
    bool nav_buttons = true;       // Back, Start and All apps; gestures work either way
    bool sounding = false;         // an app is playing sound
    Color accent = rgb(0x6D45E6);
    float text_scale = 1;          // 1, 1.15 or 1.3
    bool reduce_motion = false;
    bool start_wallpaper = false;  // the wallpaper behind Start, instead of black
    int wallpaper = 0;             // which of start::Scene
    float hour = 22.8f;
    int year = 2026, month = 12, day = 23;
    std::string clock = "22:48", date = "Wednesday, 23 December";
    // Flight mode switches every radio off.
    void set_flight(bool on) { flight = on; if (on) wifi = bluetooth = false; else wifi = true; }
};
} // namespace parama::ui
