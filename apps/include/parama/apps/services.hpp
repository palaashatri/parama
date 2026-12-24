// What some apps need from the machine under them. Each is handed to the app;
// without one the app says so and shows no control for it. The PC preview
// provides them.
#pragma once
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include "parama/ui/canvas.hpp"
namespace parama::apps {
// Where sound goes: 44,100 stereo frames a second, two 16-bit samples each.
class Speaker {
public:
    static constexpr int kRate = 44100;
    virtual std::size_t queued() const = 0; // frames taken but not yet heard
    virtual void queue(std::span<const std::int16_t> stereo) = 0;
    virtual void clear() = 0;
protected:
    ~Speaker() = default;
};
class Viewfinder {
public:
    // Draws over the whole surface what the camera sees now.
    virtual void capture(ui::Surface& into, float seconds) = 0;
    virtual std::string_view name() const = 0; // shown over the picture
protected:
    ~Viewfinder() = default;
};
// A telephone line, for calls and text messages.
class Line {
public:
    enum class Call { none, calling, ringing, connected };
    struct Text { std::string number, body; };
    virtual std::string_view warning() const = 0; // shown wherever a call or text is made
    virtual bool dial(std::string_view number) = 0;
    virtual void answer() = 0;
    virtual void hang_up() = 0;
    virtual Call call() const = 0;
    virtual std::string_view other() const = 0; // the number at the other end of a call
    virtual bool send(const Text& text) = 0;
    virtual std::optional<Text> receive() = 0;  // the next text not yet taken
protected:
    ~Line() = default;
};
struct Contact { std::string name, number; };
using Contacts = std::vector<Contact>;
} // namespace parama::apps
