// Shared by the parts of the phone's shell.
#pragma once
#include <algorithm>
#include <cmath>
#include "parama/start/face.hpp"
#include "parama/start/shell.hpp"
#include "parama/ui/picture.hpp"
namespace parama::start {
// The design's measurements, on a screen 390 units wide.
constexpr float kStatus = 36, kNav = 52, kHandle = 22, kEdgeSwipe = 18, kSwipe = 60, kMargin = 14, kGap = 10, kTop = kStatus + 6;
constexpr float kRow = 53, kListTop = 131, kEntry = 230;
} // namespace parama::start
