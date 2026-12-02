#include <pal.h>

int main() {
    pal::App app(pal::AppConfig::headless());
    if (!app.start())
        return 1;
    for (int i = 0; i < 10 && app.isRunning(); ++i)
        if (!app.update())
            return 1;
    app.stop();
}
