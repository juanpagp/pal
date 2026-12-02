#include <iostream>
#include <pal.h>
int main() {
    pal::App app({.window = pal::WindowConfig{.title = "PAL input"}});
    if (auto s = app.start(); !s) {
        std::cerr << s.error().message << '\n';
        return 1;
    }
    while (app.isRunning()) {
        if (!app.pollEvents())
            return 1;
        if (app.input()->pressed(pal::ScanCode::escape))
            app.requestStop();
    }
}
