#pragma once
#include <cstdint>
namespace pal {
/// Typed resource identity. Zero device denotes an empty handle.
template <class Tag> struct Handle {
    std::uint64_t device{};
    std::uint32_t index{}, generation{};
    explicit operator bool() const { return device != 0; }
    bool operator==(const Handle&) const = default;
};
using ModelHandle = Handle<struct ModelTag>;
using MeshHandle = Handle<struct MeshTag>;
using MaterialHandle = Handle<struct MaterialTag>;
using TextureHandle = Handle<struct TextureTag>;
} // namespace pal
