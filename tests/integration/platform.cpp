#include <SDL3/SDL.h>
#include <algorithm>
#include <pal.h>
#include <stdexcept>
#define CHECK(x)                                                                                             \
    do {                                                                                                     \
        if (!(x))                                                                                            \
            throw std::runtime_error(#x);                                                                    \
    } while (false)
void standaloneEvents() {
    using namespace pal;
    auto window = Window::create({"Input order", 96, 64});
    CHECK(window && (**window).pollEvents());
    SDL_Event button{}, axis{}, wheel{};
    button.button.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    button.button.windowID = (**window).id();
    button.button.down = true;
    button.button.button = SDL_BUTTON_LEFT;
    axis.gaxis.type = SDL_EVENT_GAMEPAD_AXIS_MOTION;
    axis.gaxis.which = 91;
    axis.gaxis.value = 1234;
    wheel.wheel.type = SDL_EVENT_MOUSE_WHEEL;
    wheel.wheel.windowID = (**window).id();
    wheel.wheel.y = 2;
    CHECK(SDL_PushEvent(&button) && SDL_PushEvent(&axis) && SDL_PushEvent(&wheel));
    auto& w = **window;
    CHECK(w.pollEvents());
    auto events = w.events();
    auto i = std::ranges::find_if(events, [](auto& v) { return std::holds_alternative<MouseButton>(v); });
    CHECK(events.end() - i >= 3 && std::get<GamepadEvent>(i[1]).value == 1234 &&
          std::get<MouseWheel>(i[2]).delta.y == 2);
    CHECK(w.input().mousePressed(SDL_BUTTON_LEFT) && w.input().wheel().y == 2);
    CHECK(w.pollEvents() && !w.input().mousePressed(SDL_BUTTON_LEFT) &&
          w.input().mouseHeld(SDL_BUTTON_LEFT) && w.input().wheel().y == 0);
}
int main() {
    standaloneEvents();
    using namespace pal;
    CHECK(SDL_InitSubSystem(SDL_INIT_VIDEO));
    auto foreign = std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)>(
        SDL_CreateWindow("Host SDL", 96, 64, SDL_WINDOW_HIDDEN), SDL_DestroyWindow);
    CHECK(foreign);
    auto owned = Window::create({"Test", 160, 120}, true);
    CHECK(owned);
    Window& w = **owned;
    App app({.surface = std::ref(w)});
    CHECK(app.start() && app.pollEvents());
    SDL_Event e{};
    e.key.type = SDL_EVENT_KEY_DOWN;
    e.key.windowID = w.id();
    e.key.scancode = SDL_SCANCODE_A;
    e.key.key = SDLK_A;
    e.key.down = true;
    SDL_Event host{};
    host.window.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
    host.window.windowID = SDL_GetWindowID(foreign.get());
    SDL_Event user{};
    user.type = SDL_RegisterEvents(1);
    CHECK(SDL_PushEvent(&host) && SDL_PushEvent(&user) && SDL_PushEvent(&e));
    SDL_Event text{};
    text.text.type = SDL_EVENT_TEXT_INPUT;
    text.text.windowID = w.id();
    text.text.text = "ñ";
    CHECK(SDL_PushEvent(&text) && app.pollEvents());
    SDL_Event found{};
    CHECK(SDL_PeepEvents(&found, 1, SDL_GETEVENT, host.type, host.type) == 1 &&
          found.window.windowID == host.window.windowID);
    CHECK(SDL_PeepEvents(&found, 1, SDL_GETEVENT, user.type, user.type) == 1);
    auto events = w.events();
    auto key = std::ranges::find_if(events, [](auto& v) { return std::holds_alternative<KeyEvent>(v); });
    CHECK(key != events.end() && key + 1 != events.end() && std::holds_alternative<TextEvent>(key[1]));
    CHECK(app.input()->held(ScanCode::a) && app.input()->pressed(ScanCode::a));
    CHECK(app.input()->text() == "ñ" && w.events().size() >= 2);
    CHECK(app.pollEvents() && app.input()->held(ScanCode::a) && !app.input()->pressed(ScanCode::a) &&
          app.input()->text().empty());
    e.key.type = SDL_EVENT_KEY_UP;
    e.key.down = false;
    CHECK(SDL_PushEvent(&e) && app.pollEvents() && app.input()->released(ScanCode::a) &&
          !app.input()->held(ScanCode::a));
    SDL_Event close{};
    close.window.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
    close.window.windowID = w.id();
    CHECK(SDL_PushEvent(&close) && app.update() && !app.isRunning());
    app.stop();
    CHECK(w.nativeSurface() && w.resize({200, 140}) && w.pollEvents());
    App bad({.window = WindowConfig{.width = 0}});
    CHECK(!bad.start() && !bad.start() && !bad.window());
    App ignored({.surface = std::ref(w), .stopOnClose = false});
    CHECK(ignored.start() && SDL_PushEvent(&close) && ignored.update() && ignored.isRunning());
    foreign.reset();
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
}
