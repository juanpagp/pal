#include <pal/platform/window.h>
#include <type_traits>
namespace pal {
void Input::advance(std::span<const Event> events) {
    pressed_.clear();
    released_.clear();
    mousePressed_.clear();
    mouseReleased_.clear();
    delta_ = {};
    wheel_ = {};
    text_.clear();
    for (const auto& event : events)
        std::visit(
            [&](const auto& e) {
                using T = std::decay_t<decltype(e)>;
                if constexpr (std::is_same_v<T, KeyEvent>) {
                    if (e.down) {
                        if (held_.insert(e.physical).second && !e.repeat)
                            pressed_.insert(e.physical);
                    } else {
                        held_.erase(e.physical);
                        released_.insert(e.physical);
                    }
                } else if constexpr (std::is_same_v<T, TextEvent>)
                    text_ += e.text;
                else if constexpr (std::is_same_v<T, MouseMotion>) {
                    position_ = e.position;
                    delta_.x += e.delta.x;
                    delta_.y += e.delta.y;
                } else if constexpr (std::is_same_v<T, MouseWheel>) {
                    wheel_.x += e.delta.x;
                    wheel_.y += e.delta.y;
                } else if constexpr (std::is_same_v<T, MouseButton>) {
                    if (e.down) {
                        if (mouseHeld_.insert(e.button).second)
                            mousePressed_.insert(e.button);
                    } else {
                        mouseHeld_.erase(e.button);
                        mouseReleased_.insert(e.button);
                    }
                } else if constexpr (std::is_same_v<T, FocusEvent>) {
                    if (!e.focused) {
                        released_.insert(held_.begin(), held_.end());
                        held_.clear();
                        mouseReleased_.insert(mouseHeld_.begin(), mouseHeld_.end());
                        mouseHeld_.clear();
                    }
                }
            },
            event);
}
#ifndef PAL_HAS_SDL
Result<std::unique_ptr<Window>> Window::create(const WindowConfig&, bool) {
    return fail(ErrorCategory::platform, ErrorCode::featureUnavailable,
                "PAL was built with platform_sdl disabled");
}
#endif
} // namespace pal
