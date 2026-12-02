#pragma once
#include <string_view>

#define PAL_API

namespace pal {
/// Version of the linked library.
PAL_API std::string_view version() noexcept;
} // namespace pal
