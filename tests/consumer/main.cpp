#include <iostream>
#if defined(__linux__) && defined(PAL_CONSUMER_RENDER)
#include <pal/interop/x11.h>
#endif
#include <pal.h>
#include <thread>
int main() {
#ifdef PAL_CONSUMER_RENDER
    pal::App app({.renderer = pal::RendererConfig{}, .offscreen = pal::Extent{48, 48}});
    pal::Scene scene;
    auto camera = scene.createEntity();
    camera.transform().position = {0, 2, 3};
    if (!camera.transform().lookAt({0, 0, 0}))
        return 1;
    camera.addComponent<pal::Camera>();
    scene.createEntity().addComponent<pal::MeshRenderer>(pal::mesh::PLANE);
    if (!scene.setActiveCamera(camera) || !app.setScene(scene))
        return 2;
#elif defined(PAL_CONSUMER_WINDOW)
    pal::App app({.window = pal::WindowConfig{"PAL SDK consumer", 96, 64}});
#else
    pal::App app(pal::AppConfig::headless());
#endif
    if (auto status = app.start(); !status) {
        std::cerr << status.error().message << '\n';
        return 3;
    }
    if (!app.update())
        return 4;
#ifdef PAL_CONSUMER_RENDER
#ifdef __linux__
    auto* display = XOpenDisplay(nullptr);
    if (!display)
        return 8;
    auto xid = XCreateSimpleWindow(display, DefaultRootWindow(display), 0, 0, 48, 48, 0, 0, 0);
    XMapWindow(display, xid);
    XSync(display, False);
    auto attached = app.renderer()->attach(pal::interop::SurfaceAccess::x11(xid, {48, 48}));
    if (!attached || !app.renderer()->detach(*attached))
        return 9;
    XDestroyWindow(display, xid);
    XCloseDisplay(display);
#endif
    using namespace std::chrono_literals;
    auto& renderer = *app.renderer();
    const auto deadline = std::chrono::steady_clock::now() + 10s;
    auto pixels = renderer.readback({.scene = scene});
    while (!pixels && pixels.error().code == pal::ErrorCode::busy &&
           std::chrono::steady_clock::now() < deadline)
        pixels = renderer.readback({.scene = scene});
    if (!pixels)
        return 5;
    while (pixels->wait_for(0s) != std::future_status::ready) {
        if (std::chrono::steady_clock::now() >= deadline || !renderer.pollCallbacks())
            return 6;
        std::this_thread::yield();
    }
    auto frame = pixels->get();
    if (frame.size != pal::Extent{48, 48} || frame.rgba[4 * (24 * 48 + 24)] <= std::byte{30} ||
        frame.rgba[0] != std::byte{0})
        return 7;
#endif
    return 0;
}
