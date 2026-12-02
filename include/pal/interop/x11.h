#pragma once
// Include this opt-in bridge in translation units that use both Xlib and PAL.
// Xlib declares these as macros, including inside qualified C++ names.
#include <X11/Xlib.h>
#undef Status
#undef None
#include <pal/interop/native.h>
