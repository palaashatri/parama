// The built-in line icons, drawn on a 48-unit square.
#pragma once
#include "parama/ui/canvas.hpp"
namespace parama::ui {
enum class Icon { phone, messages, calendar, files, calculator, notes, browser, settings, photos, clock, camera, habits,
                  back, list, search, close, resize, unpin, pin, warning,
                  wifi, bluetooth, flight, rotate, plus, check, share, trash, more, chevron_up, shift, erase, arrow_left, file, music,
                  minimise, maximise, video, play, pause, next, previous, send };
void draw_icon(Canvas& canvas, Icon icon, Rect area, Color color, float line = 3);
} // namespace parama::ui
