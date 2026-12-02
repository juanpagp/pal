#pragma once
#include <filament/Box.h>
#include <filament/Engine.h>
#include <filament/MaterialInstance.h>
#include <filament/SwapChain.h>
#include <limits>
#include <pal/render/renderer.h>

namespace pal::gpu {
namespace f = filament;
inline auto invalid(std::string message) {
    return fail(ErrorCategory::render, ErrorCode::invalidArgument, std::move(message), "Filament");
}
inline auto failure(std::string message) {
    return fail(ErrorCategory::render, ErrorCode::backendFailure, std::move(message), "Filament");
}
inline auto stale() {
    return fail(ErrorCategory::render, ErrorCode::staleHandle, "Released resource or foreign device",
                "Filament");
}
template <class T> auto own(f::Engine& engine, T* p) {
    return std::shared_ptr<T>(p, [&engine](T* object) {
        if (object)
            engine.destroy(object);
    });
}
template <class H, class T> class Pool {
    struct Slot {
        unsigned generation = 1;
        std::shared_ptr<T> resource;
    };
    std::uint64_t device_;
    std::vector<Slot> slots_;
    std::vector<unsigned> free_;

  public:
    explicit Pool(std::uint64_t device) : device_(device) {}
    H put(std::shared_ptr<T> value) {
        unsigned i;
        if (free_.empty()) {
            if (slots_.size() >= std::numeric_limits<unsigned>::max())
                throw std::length_error("Resource pool exhausted");
            i = static_cast<unsigned>(slots_.size());
            slots_.emplace_back();
        } else {
            i = free_.back();
            free_.pop_back();
        }
        slots_[i].resource = std::move(value);
        return {device_, i, slots_[i].generation};
    }
    std::shared_ptr<T> get(H h) const {
        if (h.device != device_ || h.index >= slots_.size() || slots_[h.index].generation != h.generation)
            return {};
        return slots_[h.index].resource;
    }
    Status release(H h) {
        if (!get(h))
            return stale();
        auto& slot = slots_[h.index];
        if (slot.generation != std::numeric_limits<unsigned>::max())
            free_.push_back(h.index);
        ++slot.generation;
        slot.resource.reset();
        return {};
    }
};
struct Mesh {
    std::shared_ptr<f::VertexBuffer> vertices;
    std::shared_ptr<f::IndexBuffer> indices;
    f::Box bounds;
};
struct Material {
    std::shared_ptr<f::Texture> normal;
    std::shared_ptr<f::MaterialInstance> instance;
    TextureHandle texture;
};
class Resources {
    f::Engine& engine_;
    std::shared_ptr<class ModelLoader> loader_;
    std::shared_ptr<f::Material> unlit_, lit_;
    std::shared_ptr<f::Texture> flat_;
    std::array<std::shared_ptr<Mesh>, 3> primitives_;
    Result<std::shared_ptr<Mesh>> buildMesh(const MeshData&);
    Result<std::shared_ptr<f::Texture>> buildTexture(const TextureDesc&);
    Result<std::shared_ptr<Material>> buildMaterial(const MaterialDesc&);

  public:
    Pool<ModelHandle, struct Model> models;
    Pool<MeshHandle, Mesh> meshes;
    Pool<TextureHandle, f::Texture> textures;
    Pool<MaterialHandle, Material> materials;
    std::shared_ptr<Material> neutral;
    Resources(f::Engine& e, std::uint64_t id)
        : engine_(e), models(id), meshes(id), textures(id), materials(id) {}
    Status init();
    Result<ModelHandle> loadModel(const std::filesystem::path&);
    Result<MeshHandle> mesh(const MeshData& data);
    Result<TextureHandle> texture(const TextureDesc& data);
    Result<MaterialHandle> material(const MaterialDesc& data);
    Result<std::shared_ptr<Mesh>> resolve(const MeshRenderer&);
};
} // namespace pal::gpu
