#include <iostream>
#include <pal.h>
#include <stdexcept>
#define CHECK(x)                                                                                             \
    do {                                                                                                     \
        if (!(x))                                                                                            \
            throw std::runtime_error(#x);                                                                    \
    } while (false)
int main() {
    using namespace pal;
    App a(AppConfig::headless()), b;
    CHECK(!a.update());
    CHECK(a.start() && b.start());
    CHECK(!a.start());
    CHECK(a.update() && a.deltaTime() == 0);
    CHECK(!a.updateScene(-1));
    a.requestStop();
    CHECK(!a.isRunning() && b.isRunning());
    a.stop();
    a.stop();
    CHECK(!a.update() && !a.start());
    App invalid({.platform = PlatformKind::None, .window = WindowConfig{}});
    Entity borrowed;
    {
        Scene scene;
        borrowed = scene.createEntity();
        CHECK(invalid.setScene(scene));
    }
    CHECK(!invalid.start() && !borrowed.valid() && !invalid.window() && !invalid.renderer());
    App disabled({.renderer = RendererConfig{GraphicsAPI::None}});
    CHECK(disabled.start() && disabled.update() && !disabled.renderer());
    Transform t;
    t.position = {5, 10, 5};
    CHECK(t.lookAt({0, 0, 0}));
    Vec3 aim = transformPoint(t.matrix(), {0, 0, -std::sqrt(150.f)});
    CHECK(dot(aim, aim) < 1e-8);
    CHECK(!t.lookAt(t.position));
    auto projection = perspective(radians({60}), 2, .1f, 100.f);
    CHECK(projection && std::abs(transformPoint(*projection, {0, 0, -.1f}).z + 1) < 1e-5);
    auto extreme = perspective(radians({60}), 1, 1e20f, 1e30f);
    CHECK(extreme && std::isfinite((*extreme)(2, 3)) && (*extreme)(2, 3) < -1e20f);
    CHECK(!perspective(radians({60}), 1, 2e38f, 3e38f));
    CHECK(std::abs(toSRGB(fromSRGB({.3f, .6f, .9f, 1})).r - .3f) < 1e-5);
}
