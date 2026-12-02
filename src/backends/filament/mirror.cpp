#include "mirror.h"
#include <filament/RenderableManager.h>
#include <filament/TransformManager.h>
#include <filament/Viewport.h>
#include <utils/EntityManager.h>

namespace pal::gpu {
namespace {
f::math::mat4f convert(const Mat4& m) {
    f::math::mat4f result;
    for (int col = 0; col < 4; ++col)
        for (int row = 0; row < 4; ++row)
            result[col][row] = m(row, col);
    return result;
}
} // namespace
Mirror::Mirror(f::Engine& e, Resources& resources)
    : engine_(e), resources_(resources), scene_(own(e, e.createScene())), view_(own(e, e.createView())),
      cameraId_(e.getEntityManager().create()), camera_(e.createCamera(cameraId_)) {
    view_->setScene(scene_.get());
    view_->setCamera(camera_);

    view_->setShadowingEnabled(true);
    view_->setShadowType(f::View::ShadowType::PCF);

    f::View::AmbientOcclusionOptions ao{};

    ao.enabled = true;
    ao.radius = 0.6f;
    ao.power = 1.5f;
    ao.intensity = 1.5f;
    ao.resolution = 0.5f;
    ao.quality = f::View::QualityLevel::HIGH;
    ao.bentNormals = true;

    view_->setAmbientOcclusionOptions(ao);

    // Bloom
    f::View::BloomOptions bloom{};
    bloom.enabled = true;
    bloom.strength = 0.08f;
    view_->setBloomOptions(bloom);

    // Temporal anti-aliasing
    f::View::TemporalAntiAliasingOptions taa{};
    taa.enabled = true;
    view_->setTemporalAntiAliasingOptions(taa);

    // Screen-space reflections
    f::View::ScreenSpaceReflectionsOptions ssr{};
    ssr.enabled = false;
    view_->setScreenSpaceReflectionsOptions(ssr);

    // HDR quality
    f::View::RenderQuality quality{};
    quality.hdrColorBuffer = f::View::QualityLevel::HIGH;
    view_->setRenderQuality(quality);
}
void Mirror::erase(Entry& entry) {
    entry.placement.reset();
    scene_->remove(entry.id);
    engine_.destroy(entry.id);
    engine_.getEntityManager().destroy(entry.id);
}
void Mirror::clear() {
    for (auto& [_, entry] : entries_)
        erase(entry);
    entries_.clear();
    source_.reset();
}
Mirror::~Mirror() {
    clear();
    view_.reset();
    engine_.destroy(cameraId_);
    engine_.getEntityManager().destroy(cameraId_);
}
Status Mirror::syncEntity(Entity e) {
    auto* vis = e.tryGetComponent<Visibility>();
    if (vis && !vis->visible)
        return {};
    auto* model = e.tryGetComponent<ModelRenderer>();
    auto* mesh = e.tryGetComponent<MeshRenderer>();
    auto* sun = e.tryGetComponent<DirectionalLight>();
    auto* point = e.tryGetComponent<PointLight>();
    auto* spot = e.tryGetComponent<SpotLight>();
    if (!model && !mesh && !sun && !point && !spot)
        return {};
    if (int(sun != nullptr) + int(point != nullptr) + int(spot != nullptr) > 1)
        return invalid("Only one light type may be attached to an entity");
    auto& entry = entries_[(std::uint64_t(e.id().generation) << 32) | e.id().index];
    entry.seen = true;
    if (!entry.id) {
        entry.id = engine_.getEntityManager().create();
        engine_.getTransformManager().create(entry.id);
        scene_->addEntity(entry.id);
    }
    auto& transforms = engine_.getTransformManager();
    transforms.setTransform(transforms.getInstance(entry.id), convert(e.worldTransform()));
    auto asset = model ? resources_.models.get(model->model) : nullptr;
    if (model && !asset)
        log(LogLevel::warning, "Skipping released or foreign glTF asset");
    if (entry.placement && entry.placement->model() != asset.get())
        entry.placement.reset();
    if (asset && !entry.placement) {
        auto slot = asset->acquire();
        if (!slot)
            return std::unexpected(slot.error());
        entry.placement = std::make_unique<Placement>(asset, *slot, engine_, *scene_, entry.id);
    }
    auto& renderables = engine_.getRenderableManager();
    std::shared_ptr<Mesh> geometry;
    std::shared_ptr<Material> material;
    if (mesh) {
        auto result = resources_.resolve(*mesh);
        if (result)
            geometry = *result;
        else if (result.error().code == ErrorCode::staleHandle)
            log(LogLevel::warning, result.error().message);
        else
            return std::unexpected(result.error());
        material = mesh->material ? resources_.materials.get(mesh->material) : resources_.neutral;
        if (!material || (material->texture && !resources_.textures.get(material->texture))) {
            log(LogLevel::warning, "Using default material for a released material or normal map");
            material = resources_.neutral;
        }
    }
    if (geometry != entry.mesh || material != entry.material) {
        renderables.destroy(entry.id);
        entry.mesh.reset();
        entry.material.reset();
        if (geometry) {
            using RM = f::RenderableManager;
            auto result = RM::Builder(1)
                              .boundingBox(geometry->bounds)
                              .geometry(0, RM::PrimitiveType::TRIANGLES, geometry->vertices.get(),
                                        geometry->indices.get())
                              .material(0, material->instance.get())
                              .castShadows(true)
                              .receiveShadows(true)
                              .screenSpaceContactShadows(true)
                              .build(engine_, entry.id);
            if (result != RM::Builder::Success)
                return failure("Cannot create renderable");
        }
        entry.mesh = std::move(geometry);
        entry.material = std::move(material);
    }
    using LM = f::LightManager;
    auto& lights = engine_.getLightManager();
    std::optional<LM::Type> type;
    if (sun)
        type = LM::Type::DIRECTIONAL;
    if (point)
        type = LM::Type::POINT;
    if (spot) {
        type = LM::Type::SPOT;
        point = spot;
    }
    if (type != entry.light) {
        lights.destroy(entry.id);
        entry.light.reset();

        if (type) {
            LM::ShadowOptions shadows{};

            // Start with a single high-resolution shadow map.
            shadows.mapSize = 4096;
            shadows.shadowCascades = 1;
            shadows.shadowFar = 25.0f;

            // Disable additional screen-space shadowing.
            shadows.screenSpaceContactShadows = true;

            // Shadow bias.
            shadows.constantBias = 0.002f;
            shadows.normalBias = 0.5f;

            // Rasterization bias.
            shadows.polygonOffsetConstant = 0.5f;
            shadows.polygonOffsetSlope = 2.0f;

            // Disable perspective shadow-map warping.
            shadows.lispsm = false;
            shadows.stable = true;

            if (sun) {
                shadows.shadowCascades = 4;
            }

            auto result =
                LM::Builder(*type).castShadows(true).shadowOptions(shadows).build(engine_, entry.id);

            if (result != LM::Builder::Success)
                return failure("Cannot create light");
        }

        entry.light = type;
    }
    if (type) {
        auto light = lights.getInstance(entry.id);
        Color color = sun ? sun->color : point->color;
        const auto intensity = sun ? sun->intensity : point->intensity;
        if (!(intensity >= 0 && std::isfinite(intensity)) || !std::isfinite(color.r) ||
            !std::isfinite(color.g) || !std::isfinite(color.b))
            return invalid("Invalid light intensity or color");
        if (point && !(point->radius > 0 && std::isfinite(point->radius)))
            return invalid("Invalid light radius");
        if (spot && !(spot->inner.value >= 0 && spot->outer.value >= spot->inner.value &&
                      spot->outer.value <= radians({90}).value))
            return invalid("Invalid spot light cone");
        lights.setColor(light, {color.r, color.g, color.b});
        lights.setIntensity(light, intensity);
        lights.setDirection(light, {0, 0, -1});
        if (point)
            lights.setFalloff(light, point->radius);
        if (spot)
            lights.setSpotLightCone(light, spot->inner.value, spot->outer.value);
    }
    return {};
}
Status Mirror::prepare(const RenderView& desc, Viewport viewport, f::Skybox* sky, f::IndirectLight* light) {
    auto camera = desc.camera;
    if (camera && (!desc.scene || !desc.scene->isAlive(*camera) || !camera->hasComponent<Camera>()))
        return invalid("View camera must be live and belong to the view scene");
    if (!camera && desc.scene)
        camera = desc.scene->activeCamera();
    if (!(desc.exposure > 0 && std::isfinite(desc.exposure)))
        return invalid("Invalid exposure");
    view_->setViewport({static_cast<int>(viewport.left), static_cast<int>(viewport.bottom), viewport.width,
                        viewport.height});
    if (source_ != desc.scene || !camera)
        clear();
    scene_->setSkybox(camera ? sky : nullptr);
    scene_->setIndirectLight(camera ? light : nullptr);
    if (!camera)
        return {};
    source_ = desc.scene;
    source_->updateTransforms();
    auto& c = *camera->tryGetComponent<Camera>();
    float aspect = c.aspect.value_or(float(viewport.width) / float(viewport.height));
    if (!(aspect > 0 && std::isfinite(aspect) && c.nearPlane > 0 && c.farPlane > c.nearPlane &&
          std::isfinite(c.farPlane)))
        return invalid("Invalid view camera projection");
    if (c.orthographic) {
        if (!(c.orthographicHeight > 0 && std::isfinite(c.orthographicHeight)))
            return invalid("Invalid view camera projection");
        const double halfHeight = c.orthographicHeight * .5;
        const double halfWidth = halfHeight * aspect;
        camera_->setProjection(f::Camera::Projection::ORTHO, -halfWidth, halfWidth, -halfHeight, halfHeight,
                               c.nearPlane, c.farPlane);
    } else {
        if (!perspective(c.verticalFov, aspect, c.nearPlane, c.farPlane))
            return invalid("Invalid view camera projection");
        camera_->setProjection(degrees(c.verticalFov).value, aspect, c.nearPlane, c.farPlane);
    }
    camera_->setModelMatrix(convert(camera->worldTransform()));
    camera_->setExposure(8.0f,          // Aperture (f/8)
                         1.0f / 250.0f, // Shutter speed
                         100.0f         // ISO
    );

    for (auto& [_, entry] : entries_)
        entry.seen = false;
    Status result;
    source_->query<Transform>().each([&](Entity e, Transform&) {
        if (result)
            result = syncEntity(e);
    });
    for (auto it = entries_.begin(); it != entries_.end();) {
        if (it->second.seen)
            ++it;
        else {
            erase(it->second);
            it = entries_.erase(it);
        }
    }
    return result;
}
} // namespace pal::gpu
