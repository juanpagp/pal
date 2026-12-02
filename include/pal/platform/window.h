#pragma once
#include <memory>
#include <pal/core/math.h>
#include <pal/platform/surface.h>
#include <unordered_set>
#include <variant>

namespace pal {
/// Physical keys use USB HID usage values. Logical keys reflect the active keyboard layout.
enum class ScanCode : unsigned {
    unknown = 0,
    a = 4,
    d = 7,
    s = 22,
    w = 26,
    enter = 40,
    escape = 41,
    space = 44,
    leftShift = 225,
    rightShift = 229,
    right = 79,
    left = 80,
    down = 81,
    up = 82
};
using KeyCode = std::uint32_t;
struct KeyEvent {
    ScanCode physical;
    KeyCode logical;
    bool down, repeat;
};
struct TextEvent {
    std::string text;
};
struct MouseMotion {
    Vec2 position, delta;
};
struct MouseButton {
    unsigned button;
    bool down;
};
struct MouseWheel {
    Vec2 delta;
};
enum class GamepadAction { connected, disconnected, axis, pressed, released };
struct GamepadEvent {
    unsigned device;
    GamepadAction action;
    unsigned control{};
    int value{};
};
struct ResizeEvent {
    Extent logical, framebuffer;
};
struct CloseEvent {};
struct FocusEvent {
    bool focused;
};
struct MinimizeEvent {
    bool minimized;
};
using Event = std::variant<KeyEvent, TextEvent, MouseMotion, MouseButton, MouseWheel, GamepadEvent,
                           ResizeEvent, CloseEvent, FocusEvent, MinimizeEvent>;

/// Snapshot from one poll. Held state survives until release or loss of focus.
class PAL_API Input {
    std::unordered_set<ScanCode> held_, pressed_, released_;
    std::unordered_set<unsigned> mouseHeld_, mousePressed_, mouseReleased_;
    Vec2 position_{}, delta_{}, wheel_{};
    std::string text_;

  public:
    void advance(std::span<const Event> events);
    bool held(ScanCode k) const { return held_.contains(k); }
    bool pressed(ScanCode k) const { return pressed_.contains(k); }
    bool released(ScanCode k) const { return released_.contains(k); }
    bool mouseHeld(unsigned b) const { return mouseHeld_.contains(b); }
    bool mousePressed(unsigned b) const { return mousePressed_.contains(b); }
    bool mouseReleased(unsigned b) const { return mouseReleased_.contains(b); }
    Vec2 mousePosition() const { return position_; }
    Vec2 mouseDelta() const { return delta_; }
    Vec2 wheel() const { return wheel_; }
    std::string_view text() const { return text_; }
};
/// A desktop window owns its event queue. Operations are confined to the platform main thread.
class PAL_API Window {
  public:
    virtual ~Window() = default;
    static Result<std::unique_ptr<Window>> create(const WindowConfig& config = {}, bool renderable = false);
    virtual Status pollEvents() = 0;
    virtual std::span<const Event> events() const = 0;
    virtual Input& input() = 0;
    virtual unsigned id() const = 0;
    virtual Extent size() const = 0;
    virtual Extent framebufferSize() const = 0;
    virtual bool minimized() const = 0;
    virtual Status resize(Extent size) = 0;
    virtual Status minimize() = 0;
    virtual Status restore() = 0;
    virtual Result<NativeSurface> nativeSurface() const = 0;
};
} // namespace pal
