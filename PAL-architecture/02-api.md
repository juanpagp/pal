# 02 — Public API contract

Illustrative C++23 signatures; implementation agent must keep examples compiled in CI. Include <pal.h> for convenience or <pal/core/...> etc. for minimal use.

```cpp
namespace pal {
enum class GraphicsAPI { Auto, OpenGL, Vulkan, Metal, None };
enum class PlatformKind { Auto, SDL, None };
struct WindowConfig { std::string title = "PAL"; uint32_t width=1280, height=720; bool resizable=true; };
struct RendererConfig { GraphicsAPI backend=GraphicsAPI::Auto; bool vsync=true; };
struct AppConfig {
    PlatformKind platform=PlatformKind::Auto;
    std::optional<WindowConfig> window;
    std::optional<RendererConfig> renderer;
    static AppConfig headless();
};
using Status = std::expected<void, Error>;
class App {
public:
    explicit App(AppConfig);
    ~App();
    Status start();
    Status update();
    Status pollEvents();
    Status updateScene(double seconds);
    Status render();
    Status setScene(Scene scene);
    void clearScene();
    bool isRunning() const noexcept;
    void requestStop() noexcept;
    void stop() noexcept;
    double deltaTime() const noexcept;
    // Nullable non-owning service accessors; valid until stop.
    Window* window() noexcept;
    Renderer* renderer() noexcept;
    Input* input() noexcept;
};
}
```
AppConfig additionally supports explicit existing Window and NativeSurface attachments via a tagged surface-source variant; mutually exclusive with owned WindowConfig. Offscreen config has explicit dimensions and no window. Invalid combinations fail start. Default AppConfig is service-free except Auto platform resolution when requested by a window; headless explicitly sets None. Renderer None disables graphics; no window needed for offscreen. No implicit scene creation.

## Minimal rendered application
```cpp
#include <pal.h>
int main() {
    using namespace pal;
    App app({.window=WindowConfig{.title="PAL demo"},
             .renderer=RendererConfig{}});
    Scene scene{"test"};
    auto cam = scene.createEntity("Camera");
    cam.transform().position = {5,10,5};
    cam.transform().lookAt({0,0,0});
    cam.addComponent<Camera>();
    auto floor = scene.createEntity("Floor");
    floor.transform().scale = {100,1,100};
    floor.addComponent<MeshRenderer>(mesh::PLANE);
    if (!scene.setActiveCamera(cam)) return 1;
    if (!app.setScene(scene) || !app.start()) return 1;
    while (app.isRunning()) {
        if (!app.update()) return 1;
    }
}
```
Default primitive material is unlit neutral gray so example is visible without lights; lit materials require lighting. Camera defaults perspective 60 degrees vertical, near 0.1, far 1000, auto aspect. Plane lies XZ, normal +Y, unit width/depth, centered origin. No hidden lighting or skybox. lookAt sets local rotation using -Z forward and +Y up, rejects degenerate target; example camera is root. Parented world-space lookAt is separate helper.

## Loop semantics
update performs pollEvents -> check stop -> sample monotonic clock -> updateScene(dt) -> render. First delta is zero; no implicit clamp. updateScene only propagates transforms and registered explicitly opted-in scene services; no gameplay callbacks in v0.1. render may skip minimized/unavailable frames and reports errors separately. vsync can block in backend; disabling it is best-effort, not a guarantee of unlimited throughput. No PAL-imposed sleeps. Manual loop may call pollEvents, run arbitrary logic, updateScene, render independently. Do not mix update and manual pumping in one frame unless intentional.

```cpp
Clock clock;
while (app.isRunning()) {
    if (!app.pollEvents()) return 1;
    if (!app.isRunning()) break;
    double dt = clock.tick();
    // user simulation / fixed-step accumulator here
    if (!app.updateScene(dt) || !app.render()) return 1;
}
```
Headless App::update still advances clock; no graphics work. Window-only mode still polls events. No scene render is a valid clear-only frame; custom views may be submitted via Renderer.

## Scene and component surface
Scene(name), createEntity(name), destroy(Entity), isAlive(Entity), setParent(child,parent), setActiveCamera(Entity), query<T...>(), clone() (future explicit deep copy). Entity: valid(), id(), name(), transform(), addComponent<T>(args...), hasComponent<T>(), tryGetComponent<T>(), removeComponent<T>(). Duplicate add fails rather than overwrites; mandatory Transform cannot be removed. For concise sample syntax addComponent returns a checked reference wrapper or throws documented programmer-error exception on duplicate; prefer tryAddComponent returning expected for dynamic input. transform() returns reference with validity precondition. Scene mutations confined to owner thread. Camera is component, not special entity subclass.

Built-ins: Transform, Camera, MeshRenderer, DirectionalLight, PointLight, SpotLight, Visibility. MeshRenderer accepts primitive descriptor or typed MeshHandle plus MaterialHandle; primitive descriptors resolve lazily on renderer attachment. Custom components are arbitrary movable C++ types. Scene contains no Filament IDs. Camera selection validated at render; removed camera clears selection. Multiple views later.

## Utility conventions
Vec2/3/4, Quat, Mat3/4, Color, AABB, Ray, radians/degrees strong wrappers, Clock, Timer, Logger, Result<T>, filesystem path helpers. Right-handed, +Y up, -Z forward, meters, column vectors, column-major matrices, quaternion x/y/z/w; angles radians internally. Linear color internally; explicit sRGB conversions. Use std::chrono, std::filesystem, std::span, std::string_view where lifetime appropriate. Public math types independent of Filament. Test projection and transform conversions. Avoid custom containers or string types without demonstrated need.
