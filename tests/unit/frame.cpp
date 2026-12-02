#include "../../src/render/frame.h"
#include <stdexcept>

int main() {
    bool failed = false, lost = false, accept = false, throwOnEnd = false;
    int begun = 0, rendered = 0, ended = 0;
    auto frame = [&] {
        return pal::detail::submitFrame(
            failed, [&] { return lost; },
            [&] {
                ++begun;
                return accept;
            },
            [&] { ++rendered; },
            [&] {
                ++ended;
                if (throwOnEnd)
                    throw std::runtime_error("device removed");
            });
    };
    if (frame() != pal::FrameResult::skipped || rendered || ended)
        return 1;
    accept = true;
    if (frame() != pal::FrameResult::rendered || rendered != 1 || ended != 1)
        return 2;
    throwOnEnd = true;
    auto error = frame();
    if (error || error.error().code != pal::ErrorCode::backendFailure || !failed)
        return 3;
    if (frame() || begun != 3 || ended != 2)
        return 4;
    failed = false;
    auto lostDuringBegin = pal::detail::submitFrame(
        failed, [&] { return lost; },
        [&] {
            lost = true;
            return false;
        },
        [&] { ++rendered; }, [&] { ++ended; });
    return lostDuringBegin || !failed || ended != 2 || rendered != 2;
}
