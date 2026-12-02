#include <pal.h>

int main() {
    pal::App app({.window = pal::WindowConfig{}, .renderer = pal::RendererConfig{}});
    if (!app.start())
        return 1;
    pal::Clock clock;
    while (app.isRunning()) {
        if (!app.pollEvents())
            return 1;
        if (!app.isRunning())
            break;
        double dt = clock.tick();
        // Application-owned simulation goes here.
        if (!app.updateScene(dt) || !app.render())
            return 1;
    }
}
