#pragma once
#include "model.h"
#include <filament/Camera.h>
#include <filament/LightManager.h>
#include <filament/Scene.h>
#include <filament/View.h>
#include <unordered_map>
#include <utils/Entity.h>

namespace pal::gpu {
class Mirror {
    struct Entry {
        utils::Entity id;
        std::shared_ptr<Mesh> mesh;
        std::shared_ptr<Material> material;
        std::optional<f::LightManager::Type> light;
        std::unique_ptr<Placement> placement;
        bool seen{};
    };
    f::Engine& engine_;
    Resources& resources_;
    std::optional<Scene> source_;
    std::shared_ptr<f::Scene> scene_;
    std::shared_ptr<f::View> view_;
    utils::Entity cameraId_;
    f::Camera* camera_;
    std::unordered_map<std::uint64_t, Entry> entries_;
    void erase(Entry&);
    Status syncEntity(Entity e);
    void clear();

  public:
    Mirror(f::Engine&, Resources&);
    ~Mirror();
    Status prepare(const RenderView&, Viewport, f::Skybox*, f::IndirectLight*);
    f::View* view() const { return view_.get(); }
};
} // namespace pal::gpu
