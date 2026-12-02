#pragma once
#include <cstdint>
#include <pal/core/core.h>

namespace pal {
namespace interop {
struct SurfaceAccess;
}
/// Non-owning native window token. Obtain from Window or the opt-in interop header.
class NativeSurface {
    friend struct interop::SurfaceAccess;
    std::uintptr_t handle_{};
    enum class Kind { none, x11, win32 } kind_{};
    Extent pixels_{};

  public:
    Extent size() const noexcept { return pixels_; }
    void resize(Extent pixels) noexcept { pixels_ = pixels; }
    bool valid() const noexcept { return handle_ != 0; }
};
struct WindowConfig {
    std::string title = "PAL";
    unsigned width = 1280, height = 720;
    bool resizable = true;
};
enum class PlatformKind { Auto, SDL, None };
} // namespace pal
