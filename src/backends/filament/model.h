#pragma once
#include "resources.h"
#include <filament/Scene.h>
#include <gltfio/AssetLoader.h>
#include <gltfio/FilamentAsset.h>
#include <gltfio/FilamentInstance.h>
#include <gltfio/MaterialProvider.h>
#include <gltfio/TextureProvider.h>

namespace pal::gpu {
namespace gltf = f::gltfio;
class ModelLoader {
    f::Engine& engine_;
    std::unique_ptr<gltf::MaterialProvider> materials_;
    std::unique_ptr<gltf::TextureProvider> images_, ktx_;
    gltf::AssetLoader* loader_{};

  public:
    explicit ModelLoader(f::Engine&);
    ~ModelLoader();
    Result<std::shared_ptr<struct Model>> load(const std::filesystem::path&);
    gltf::AssetLoader& loader() { return *loader_; }
};
struct Model {
    std::shared_ptr<gltf::FilamentAsset> asset;
    struct Instance {
        gltf::FilamentInstance* object;
        bool used;
    };
    std::vector<Instance> instances;
    ModelLoader& loader;
    explicit Model(ModelLoader& l) : loader(l) {}
    Result<size_t> acquire();
};
/// One independent transform hierarchy per placement. gltfio owns the instances in the asset.
class Placement {
    std::shared_ptr<Model> model_;
    f::Engine& engine_;
    f::Scene& scene_;
    size_t slot_;

  public:
    Placement(std::shared_ptr<Model>, size_t, f::Engine&, f::Scene&, utils::Entity);
    ~Placement();
    const Model* model() const { return model_.get(); }
};
} // namespace pal::gpu
