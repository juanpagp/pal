#include <SDL3/SDL.h>
#include <climits>
#include <exception>
#include <pal/interop/native.h>
#include <pal/platform/window.h>
#include <unordered_map>

static_assert(SDL_VERSION == SDL_VERSIONNUM(3, 4, 18), "PAL requires the pinned SDL 3.4.18 headers");
namespace pal {
namespace {
auto error(std::string operation) {
    return fail(ErrorCategory::platform, ErrorCode::backendFailure, operation + ": " + SDL_GetError(),
                "SDL3");
}
bool validSize(Extent s) { return s.width && s.height && s.width <= INT_MAX && s.height <= INT_MAX; }
Extent measure(SDL_Window* window, bool pixels) {
    int w = 0, h = 0;
    if (pixels)
        SDL_GetWindowSizeInPixels(window, &w, &h);
    else
        SDL_GetWindowSize(window, &w, &h);
    return {static_cast<unsigned>(w), static_cast<unsigned>(h)};
}
struct Dispatcher {
    bool initialized{};
    bool hostPumpsGlobals{};
    std::unordered_map<unsigned, std::vector<Event>> queues;
    std::unordered_map<unsigned, std::unique_ptr<SDL_Gamepad, decltype(&SDL_CloseGamepad)>> gamepads;
    ~Dispatcher() {
        gamepads.clear();
        if (initialized)
            SDL_QuitSubSystem(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD);
    }
    void send(unsigned id, Event event) {
        if (id == 0) {
            for (auto& [_, q] : queues)
                q.push_back(event);
        } else if (auto it = queues.find(id); it != queues.end())
            it->second.push_back(std::move(event));
    }
    struct Pending {
        SDL_Event event;
        std::string text;
    };
    static bool handlesWindowEvent(Uint32 type) {
        switch (type) {
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
        case SDL_EVENT_WINDOW_FOCUS_GAINED:
        case SDL_EVENT_WINDOW_FOCUS_LOST:
        case SDL_EVENT_WINDOW_MINIMIZED:
        case SDL_EVENT_WINDOW_RESTORED:
        case SDL_EVENT_WINDOW_RESIZED:
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP:
        case SDL_EVENT_TEXT_INPUT:
        case SDL_EVENT_MOUSE_MOTION:
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP:
        case SDL_EVENT_MOUSE_WHEEL:
            return true;
        default:
            return false;
        }
    }
    void pump() {
        struct Batch {
            Dispatcher& dispatcher;
            std::vector<Pending> items;
            std::exception_ptr failure;
        } batch{*this, {}, {}};
        SDL_PumpEvents();
        SDL_FilterEvents(
            [](void* context, SDL_Event* e) -> bool {
                auto& batch = *static_cast<Batch*>(context);
                if (batch.failure)
                    return true;
                auto& d = batch.dispatcher;
                if (auto* w = SDL_GetWindowFromEvent(e)) {
                    if (!d.queues.contains(SDL_GetWindowID(w)) ||
                        (d.hostPumpsGlobals && !handlesWindowEvent(e->type)))
                        return true;
                } else {
                    const bool broadcast =
                        e->type == SDL_EVENT_QUIT || e->type == SDL_EVENT_GAMEPAD_ADDED ||
                        e->type == SDL_EVENT_GAMEPAD_REMOVED || e->type == SDL_EVENT_GAMEPAD_AXIS_MOTION ||
                        e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || e->type == SDL_EVENT_GAMEPAD_BUTTON_UP;
                    if (d.hostPumpsGlobals || e->type >= SDL_EVENT_USER)
                        return true;
                    if (!broadcast)
                        return false;
                }
                if (e->type >= SDL_EVENT_USER)
                    return true;
                try {
                    batch.items.push_back({*e, e->type == SDL_EVENT_TEXT_INPUT ? e->text.text : ""});
                } catch (...) {
                    batch.failure = std::current_exception();
                    return true;
                }
                return false;
            },
            &batch);
        for (const auto& pending : batch.items) {
            const auto& e = pending.event;
            switch (e.type) {
            case SDL_EVENT_QUIT:
                send(0, CloseEvent{});
                break;
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
                send(e.window.windowID, CloseEvent{});
                break;
            case SDL_EVENT_WINDOW_FOCUS_GAINED:
            case SDL_EVENT_WINDOW_FOCUS_LOST:
                send(e.window.windowID, FocusEvent{e.type == SDL_EVENT_WINDOW_FOCUS_GAINED});
                break;
            case SDL_EVENT_WINDOW_MINIMIZED:
            case SDL_EVENT_WINDOW_RESTORED:
                send(e.window.windowID, MinimizeEvent{e.type == SDL_EVENT_WINDOW_MINIMIZED});
                break;
            case SDL_EVENT_WINDOW_RESIZED:
            case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
                if (auto* w = SDL_GetWindowFromID(e.window.windowID))
                    send(e.window.windowID, ResizeEvent{measure(w, false), measure(w, true)});
                break;
            case SDL_EVENT_KEY_DOWN:
            case SDL_EVENT_KEY_UP:
                send(e.key.windowID,
                     KeyEvent{static_cast<ScanCode>(e.key.scancode), e.key.key, e.key.down, e.key.repeat});
                break;
            case SDL_EVENT_TEXT_INPUT:
                send(e.text.windowID, TextEvent{pending.text});
                break;
            case SDL_EVENT_MOUSE_MOTION:
                send(e.motion.windowID,
                     MouseMotion{{e.motion.x, e.motion.y}, {e.motion.xrel, e.motion.yrel}});
                break;
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
            case SDL_EVENT_MOUSE_BUTTON_UP:
                send(e.button.windowID, MouseButton{e.button.button, e.button.down});
                break;
            case SDL_EVENT_MOUSE_WHEEL: {
                float sign = e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1.f : 1.f;
                send(e.wheel.windowID, MouseWheel{{sign * e.wheel.x, sign * e.wheel.y}});
                break;
            }
            case SDL_EVENT_GAMEPAD_ADDED:
                if (auto* pad = SDL_OpenGamepad(e.gdevice.which)) {
                    gamepads.emplace(e.gdevice.which, decltype(gamepads)::mapped_type(pad, SDL_CloseGamepad));
                    send(0, GamepadEvent{e.gdevice.which, GamepadAction::connected});
                }
                break;
            case SDL_EVENT_GAMEPAD_REMOVED:
                gamepads.erase(e.gdevice.which);
                send(0, GamepadEvent{e.gdevice.which, GamepadAction::disconnected});
                break;
            case SDL_EVENT_GAMEPAD_AXIS_MOTION:
                send(0, GamepadEvent{e.gaxis.which, GamepadAction::axis, e.gaxis.axis, e.gaxis.value});
                break;
            case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
            case SDL_EVENT_GAMEPAD_BUTTON_UP:
                send(0, GamepadEvent{e.gbutton.which,
                                     e.gbutton.down ? GamepadAction::pressed : GamepadAction::released,
                                     e.gbutton.button});
                break;
            }
        }
        if (batch.failure)
            std::rethrow_exception(batch.failure);
    }
};
Result<std::shared_ptr<Dispatcher>> dispatcher(bool renderable) {
    static std::weak_ptr<Dispatcher> active;
    if (auto d = active.lock())
        return d;
    if (SDL_GetVersion() != SDL_VERSION)
        return fail(ErrorCategory::platform, ErrorCode::featureUnavailable,
                    "SDL header/runtime version mismatch", "SDL3");
    auto d = std::make_shared<Dispatcher>();
#ifdef __linux__
    // The pinned Linux SDK expects an XID. Respect explicit SDL driver selections.
    bool hint = renderable && !SDL_GetHint(SDL_HINT_VIDEO_DRIVER) && !SDL_WasInit(SDL_INIT_VIDEO);
    if (hint)
        SDL_SetHintWithPriority(SDL_HINT_VIDEO_DRIVER, "x11", SDL_HINT_DEFAULT);
#else
    (void)renderable;
#endif
    d->hostPumpsGlobals = SDL_WasInit(SDL_INIT_VIDEO) != 0;
    bool ok = SDL_InitSubSystem(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD);
#ifdef __linux__
    if (hint)
        SDL_ResetHint(SDL_HINT_VIDEO_DRIVER);
#endif
    if (!ok)
        return error("Initialize video and gamepad");
    d->initialized = true;
    active = d;
    return d;
}
using WindowPtr = std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)>;
class SDLWindow final : public Window {
    std::shared_ptr<Dispatcher> dispatcher_;
    WindowPtr window_;
    std::vector<Event> events_;
    Input input_;

  public:
    SDLWindow(std::shared_ptr<Dispatcher> d, WindowPtr w) : dispatcher_(std::move(d)), window_(std::move(w)) {
        dispatcher_->queues.try_emplace(id());
    }
    ~SDLWindow() override { dispatcher_->queues.erase(id()); }
    Status pollEvents() override {
        dispatcher_->pump();
        events_.clear();
        events_.swap(dispatcher_->queues.at(id()));
        input_.advance(events_);
        return {};
    }
    Input& input() override { return input_; }
    std::span<const Event> events() const override { return events_; }
    unsigned id() const override { return SDL_GetWindowID(window_.get()); }
    Extent size() const override { return measure(window_.get(), false); }
    Extent framebufferSize() const override { return measure(window_.get(), true); }
    bool minimized() const override { return SDL_GetWindowFlags(window_.get()) & SDL_WINDOW_MINIMIZED; }
    Status resize(Extent s) override {
        if (!validSize(s))
            return fail(ErrorCategory::platform, ErrorCode::invalidArgument, "Invalid window size");
        if (!SDL_SetWindowSize(window_.get(), static_cast<int>(s.width), static_cast<int>(s.height)))
            return error("Resize window");
        return {};
    }
    Status minimize() override {
        if (!SDL_MinimizeWindow(window_.get()))
            return error("Minimize window");
        return {};
    }
    Status restore() override {
        if (!SDL_RestoreWindow(window_.get()))
            return error("Restore window");
        return {};
    }
    Result<NativeSurface> nativeSurface() const override {
        auto props = SDL_GetWindowProperties(window_.get());
        if (auto xid = SDL_GetNumberProperty(props, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0))
            return interop::SurfaceAccess::x11(xid, framebufferSize());
        if (auto* hwnd = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr))
            return interop::SurfaceAccess::win32(hwnd, framebufferSize());
        return fail(ErrorCategory::platform, ErrorCode::featureUnavailable,
                    "Renderer needs an X11/XWayland or Win32 window", "SDL3");
    }
};
} // namespace
Result<std::unique_ptr<Window>> Window::create(const WindowConfig& c, bool renderable) {
    if (!validSize({c.width, c.height}))
        return fail(ErrorCategory::platform, ErrorCode::invalidArgument, "Invalid window dimensions");
    auto d = dispatcher(renderable);
    if (!d)
        return std::unexpected(d.error());
    WindowPtr w(SDL_CreateWindow(c.title.c_str(), static_cast<int>(c.width), static_cast<int>(c.height),
                                 SDL_WINDOW_HIGH_PIXEL_DENSITY | (c.resizable ? SDL_WINDOW_RESIZABLE : 0)),
                SDL_DestroyWindow);
    if (!w)
        return error("Create window");
    if (!SDL_StartTextInput(w.get()))
        return error("Start text input");
    return std::make_unique<SDLWindow>(std::move(*d), std::move(w));
}
} // namespace pal
