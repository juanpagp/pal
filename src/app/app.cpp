#include <cassert>
#include <cmath>
#include <pal/app/app.h>
#include <pal/platform/window.h>
#include <pal/render/renderer.h>
#include <pal/scene/scene.h>
#include <thread>

namespace pal {
namespace {
enum class State { constructed, started, stopRequested, stopped };
auto inactive() { return fail(ErrorCategory::app, ErrorCode::invalidState, "App is not running"); }
} // namespace
struct App::Impl {
#ifndef NDEBUG
    const std::thread::id owner = std::this_thread::get_id();
#endif
    void assertOwner() const noexcept { assert(std::this_thread::get_id() == owner); }
    AppConfig config;
    State state = State::constructed;
    std::optional<Scene> scene;
    std::unique_ptr<Window> owned;
    Window* window{};
    std::unique_ptr<Renderer> renderer;
    Clock clock;
    double dt = 0;
    Status startServices();
    explicit Impl(AppConfig c) : config(std::move(c)) {}
};

App::App(AppConfig c) : impl_(std::make_unique<Impl>(std::move(c))) {}
App::~App() { stop(); }
Status App::start() {
    impl_->assertOwner();
    auto& p = *impl_;
    if (p.state != State::constructed)
        return fail(ErrorCategory::app, ErrorCode::invalidState, "App::start is single-use");
    try {
        auto result = p.startServices();
        if (result)
            p.state = State::started;
        else
            stop();
        return result;
    } catch (...) {
        stop();
        throw;
    }
}
Status App::Impl::startServices() {
    auto& p = *this;
    const auto& c = p.config;
    bool graphics = c.renderer && c.renderer->backend != GraphicsAPI::None;
    if (int(c.window.has_value()) + int(c.surface.index() != 0) + int(c.offscreen.has_value()) > 1 ||
        (c.platform == PlatformKind::None && (c.window || c.surface.index() == 1)) ||
        (c.offscreen && (!graphics || !c.offscreen->width || !c.offscreen->height)) ||
        (c.surface.index() == 2 && !graphics))
        return fail(ErrorCategory::app, ErrorCode::invalidArgument,
                    "Incompatible target and service configuration");
    if (c.window) {
        auto window = Window::create(*c.window, graphics);
        if (!window)
            return std::unexpected(window.error());
        p.owned = std::move(*window);
        p.window = p.owned.get();
    } else if (auto* borrowed = std::get_if<std::reference_wrapper<Window>>(&c.surface)) {
        p.window = &borrowed->get();
    } else if (c.platform == PlatformKind::SDL) {
        return fail(ErrorCategory::app, ErrorCode::invalidArgument, "SDL service needs a window");
    }
    if (graphics) {
        TargetDesc target;
        if (p.window) {
            auto surface = p.window->nativeSurface();
            if (!surface) {
                return std::unexpected(surface.error());
            }
            target = *surface;
        } else if (auto* native = std::get_if<NativeSurface>(&c.surface))
            target = *native;
        else if (c.offscreen)
            target = *c.offscreen;
        else {
            return fail(ErrorCategory::app, ErrorCode::invalidArgument, "Renderer needs a target");
        }
        auto device = Renderer::create(*c.renderer, target);
        if (!device) {
            return std::unexpected(device.error());
        }
        p.renderer = std::move(*device);
    }
    return {};
}
bool App::isRunning() const noexcept {
    impl_->assertOwner();
    return impl_->state == State::started;
}
void App::requestStop() noexcept {
    if (isRunning())
        impl_->state = State::stopRequested;
}
void App::stop() noexcept {
    impl_->assertOwner();
    impl_->state = State::stopped;
    impl_->scene.reset();
    impl_->renderer.reset();
    impl_->window = nullptr;
    impl_->owned.reset();
}
Window* App::window() noexcept {
    impl_->assertOwner();
    return impl_->window;
}
Renderer* App::renderer() noexcept {
    impl_->assertOwner();
    return impl_->renderer.get();
}
Input* App::input() noexcept { return window() ? &window()->input() : nullptr; }
double App::deltaTime() const noexcept {
    impl_->assertOwner();
    return impl_->dt;
}
Status App::pollEvents() {
    if (!isRunning())
        return inactive();
    if (auto* w = window()) {
        if (auto result = w->pollEvents(); !result)
            return result;
        if (impl_->config.stopOnClose)
            for (auto& event : w->events())
                if (std::holds_alternative<CloseEvent>(event))
                    requestStop();
    }
    return {};
}
Status App::updateScene(double seconds) {
    if (!isRunning())
        return inactive();
    if (!std::isfinite(seconds) || seconds < 0)
        return fail(ErrorCategory::app, ErrorCode::invalidArgument, "Invalid step duration");
    if (impl_->scene)
        impl_->scene->updateTransforms();
    return {};
}
Status App::setScene(Scene scene) {
    impl_->assertOwner();
    if (impl_->state != State::constructed && !isRunning())
        return inactive();
    if (impl_->scene != scene && renderer())
        renderer()->clearScenes();
    impl_->scene = std::move(scene);
    return {};
}
void App::clearScene() {
    impl_->assertOwner();
    impl_->scene.reset();
    if (renderer())
        renderer()->clearScenes();
}
Status App::render() {
    if (!isRunning())
        return inactive();
    if (!renderer())
        return {};
    if (window()) {
        auto size = window()->minimized() ? Extent{} : window()->framebufferSize();
        if (auto status = renderer()->resize(renderer()->defaultTarget(), size); !status)
            return status;
    }
    RenderView view{};
    view.scene = impl_->scene;
    auto frame = renderer()->renderViews({&view, 1});
    if (!frame)
        return std::unexpected(frame.error());
    return {};
}
Status App::update() {
    if (auto status = pollEvents(); !status || !isRunning())
        return status;
    impl_->dt = impl_->clock.tick();
    if (auto status = updateScene(impl_->dt); !status)
        return status;
    return render();
}
} // namespace pal
