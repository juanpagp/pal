#pragma once
#include <pal/render/renderer.h>

namespace pal::detail {
/// Filament can report device loss asynchronously or throw from any frame call.
/// A broken frame is terminal. Never retry or end it from an unwinding destructor.
template <class DeviceLost, class Begin, class Render, class End>
Result<FrameResult> submitFrame(bool& failed, DeviceLost lost, Begin begin, Render render, End end) {
    auto deviceFailure = [&] {
        failed = true;
        return fail(ErrorCategory::render, ErrorCode::backendFailure, "Rendering device lost", "Filament");
    };
    if (failed || lost())
        return deviceFailure();
    try {
        if (!begin()) {
            if (lost())
                return deviceFailure();
            return FrameResult::skipped;
        }
        render();
        end();
        if (lost())
            return deviceFailure();
        return FrameResult::rendered;
    } catch (const std::bad_alloc&) {
        failed = true;
        throw;
    } catch (const std::exception& e) {
        failed = true;
        return fail(ErrorCategory::render, ErrorCode::backendFailure, e.what(), "Filament");
    }
}
} // namespace pal::detail
