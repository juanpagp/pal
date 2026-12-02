#pragma once
#include <memory>
#include <pal/platform/surface.h>
#include <pal/render/config.h>
#include <variant>

namespace pal {
class Scene;
class Window;
class Input;
class Renderer;
using SurfaceSource = std::variant<std::monostate, std::reference_wrapper<Window>, NativeSurface>;
struct AppConfig {
    PlatformKind platform = PlatformKind::Auto;
    std::optional<WindowConfig> window;
    std::optional<RendererConfig> renderer;
    SurfaceSource surface;
    std::optional<Extent> offscreen;
    bool stopOnClose = true;
    static AppConfig headless() {
        AppConfig c;
        c.platform = PlatformKind::None;
        return c;
    }
};

/// Single-use service composition. All operations, including teardown, run on the owner thread.
class PAL_API App final {
    struct Impl;
    std::unique_ptr<Impl> impl_;

  public:
    explicit App(AppConfig config = {});
    ~App();
    App(const App&) = delete;
    App& operator=(const App&) = delete;
    Status start();
    Status update();
    Status pollEvents();
    Status updateScene(double seconds);
    Status render();
    Status setScene(Scene scene);
    void clearScene();
    Window* window() noexcept;
    Renderer* renderer() noexcept;
    Input* input() noexcept;
    bool isRunning() const noexcept;
    void requestStop() noexcept;
    void stop() noexcept;
    double deltaTime() const noexcept;
};
} // namespace pal
