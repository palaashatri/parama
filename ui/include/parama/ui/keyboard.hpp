// The on-screen keyboard. Latin letters and the usual symbols; other scripts
// arrive with text shaping.
#pragma once
#include "parama/ui/frame.hpp"
namespace parama::ui {
class Keyboard {
public:
    static constexpr float kHeight = 214;
    // type receives each character, and "\n" for Enter.
    void build(Frame& f, Rect area, const std::function<void(std::string_view)>& type, const std::function<void()>& erase);
private:
    bool shift_ = false, symbols_ = false;
};
} // namespace parama::ui
