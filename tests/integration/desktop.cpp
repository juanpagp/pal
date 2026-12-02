#include <SDL3/SDL.h>
#include <pal.h>
#include <stdexcept>
#include <thread>

#define CHECK(x)                                                                                             \
    do {                                                                                                     \
        if (!(x))                                                                                            \
            throw std::runtime_error(#x);                                                                    \
    } while (false)
// A borrowed high-density host window can report logical units independently of its native drawable.
class ScaledWindow final : public pal::Window {
    Window& host_;
    bool minimized_ = false;

  public:
    explicit ScaledWindow(Window& host) : host_(host) {}
    pal::Status pollEvents() override { return host_.pollEvents(); }
    std::span<const pal::Event> events() const override { return host_.events(); }
    pal::Input& input() override { return host_.input(); }
    unsigned id() const override { return host_.id(); }
    pal::Extent framebufferSize() const override { return host_.framebufferSize(); }
    pal::Extent size() const override {
        auto pixels = framebufferSize();
        return {pixels.width / 2, pixels.height / 2};
    }
    bool minimized() const override { return minimized_; }
    pal::Status resize(pal::Extent size) override { return host_.resize({2 * size.width, 2 * size.height}); }
    pal::Status minimize() override {
        minimized_ = true;
        return {};
    }
    pal::Status restore() override {
        minimized_ = false;
        return {};
    }
    pal::Result<pal::NativeSurface> nativeSurface() const override { return host_.nativeSurface(); }
};

int main(int argc, char**) {
    using namespace pal;
    using namespace std::chrono_literals;
    auto api = argc == 1 ? GraphicsAPI::OpenGL : GraphicsAPI::Vulkan;
    for (int run = 0; run < 2; ++run) {
        App app(
            {.window = WindowConfig{"PAL desktop test", 160, 120}, .renderer = RendererConfig{api, false}});
        CHECK(app.start() && app.update());
        auto& window = *app.window();
        auto surface = window.nativeSurface();
        CHECK(surface && surface->size() == window.framebufferSize());
        CHECK(window.resize({180, 100}));
        auto deadline = std::chrono::steady_clock::now() + 2s;
        while (window.size() != Extent{180, 100} && std::chrono::steady_clock::now() < deadline)
            CHECK(app.pollEvents());
        CHECK((window.size() == Extent{180, 100} && app.update()));
        CHECK(window.minimize() && app.pollEvents() && app.render());
        CHECK(window.restore() && app.pollEvents() && app.render());
        auto second = Window::create({"PAL second view", 100, 80}, true);
        CHECK(second);
        auto native = (**second).nativeSurface();
        CHECK(native);
        auto extra = app.renderer()->attach(*native);
        CHECK(extra);
        RenderView views[] = {{}, {.target = *extra, .clear = {1, 0, 0, 1}}};
        CHECK(app.renderer()->renderViews(views));
        SDL_Event key{};
        key.key.type = SDL_EVENT_KEY_DOWN;
        key.key.windowID = (**second).id();
        key.key.down = true;
        key.key.key = SDLK_W;
        key.key.scancode = SDL_SCANCODE_W;
        CHECK(SDL_PushEvent(&key) && app.pollEvents() && !app.input()->pressed(ScanCode::w));
        CHECK((**second).pollEvents() && (**second).input().pressed(ScanCode::w));
        CHECK(app.renderer()->detach(*extra));
        second->reset();
        SDL_Event close{};
        close.window.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
        close.window.windowID = window.id();
        CHECK(SDL_PushEvent(&close) && app.update() && !app.isRunning());
        app.stop();
    }
    auto w = Window::create({"PAL host window", 100, 100}, true);
    CHECK(w);
    auto native = (**w).nativeSurface();
    CHECK(native);
    ScaledWindow scaled(**w);
    App borrowed({.renderer = RendererConfig{api, false}, .surface = std::ref(scaled)});
    CHECK(borrowed.start() && scaled.size() != scaled.framebufferSize() && borrowed.render());
    auto pixels = scaled.framebufferSize();
    RenderView full{.viewport = Viewport{0, 0, pixels.width, pixels.height}};
    CHECK(borrowed.renderer()->renderViews({&full, 1}));
    CHECK(scaled.minimize() && borrowed.render());
    CHECK(borrowed.renderer()->renderViews({&full, 1}) == FrameResult::skipped);
    CHECK(scaled.restore() && borrowed.render());
    borrowed.stop();
    App embedded(
        {.platform = PlatformKind::None, .renderer = RendererConfig{api, false}, .surface = *native});
    CHECK(embedded.start() && !embedded.window() && embedded.update());
    embedded.stop();
    CHECK((**w).resize({90, 80}));
    App unavailable({.window = WindowConfig{}, .renderer = RendererConfig{GraphicsAPI::Metal}});
    CHECK(!unavailable.start() && !unavailable.window() && !unavailable.input() && !unavailable.renderer());
    App bad({.surface = std::ref(**w), .offscreen = Extent{90, 80}});
    CHECK(!bad.start());
}
