#include <iostream>
#include <pal.h>
#include <thread>
int main() {
    using namespace std::chrono_literals;
    auto device = pal::Renderer::create({}, pal::Extent{128, 128});
    if (!device) {
        std::cerr << device.error().message << '\n';
        return 1;
    }
    auto image = (*device)->readback({.clear = {.25f, .5f, 1, 1}});
    if (!image)
        return 1;
    auto deadline = std::chrono::steady_clock::now() + 5s;
    while (image->wait_for(0s) != std::future_status::ready) {
        if (std::chrono::steady_clock::now() >= deadline)
            return 1;
        if (!(*device)->pollCallbacks())
            return 1;
        std::this_thread::yield();
    }
    std::cout << image->get().rgba.size() << " RGBA bytes\n";
}
