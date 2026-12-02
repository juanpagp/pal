#pragma once
#include <pal/platform/surface.h>
namespace pal::interop {
/// The caller owns the XID/HWND and keeps it alive until renderer detachment.
struct SurfaceAccess {
    static NativeSurface x11(std::uintptr_t xid, Extent size) {
        return make(NativeSurface::Kind::x11, xid, size);
    }
    static NativeSurface win32(void* hwnd, Extent size) {
        return make(NativeSurface::Kind::win32, reinterpret_cast<std::uintptr_t>(hwnd), size);
    }
    static bool isX11(NativeSurface s) { return s.kind_ == NativeSurface::Kind::x11; }
    static bool isWin32(NativeSurface s) { return s.kind_ == NativeSurface::Kind::win32; }
    static void* handle(NativeSurface s) { return reinterpret_cast<void*>(s.handle_); }

  private:
    static NativeSurface make(NativeSurface::Kind kind, std::uintptr_t handle, Extent size) {
        NativeSurface s;
        s.kind_ = kind;
        s.handle_ = handle;
        s.pixels_ = size;
        return s;
    }
};
} // namespace pal::interop
