#pragma once
#include <pal/core/core.h>

namespace pal::gpu {
// Translate static OBJ geometry and MTL material bindings to an in-memory GLB.
// The model loader retains ownership of instancing, decoding and GPU lifetime.
Result<Bytes> importObj(const std::filesystem::path& path);
} // namespace pal::gpu
