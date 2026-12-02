#pragma once
#include <future>
#include <pal/platform/surface.h>
#include <pal/render/config.h>
#include <pal/scene/scene.h>

namespace pal {
struct MeshData {
    std::vector<Vec3> positions, normals;
    std::vector<Vec2> uv;
    std::vector<std::uint32_t> indices;
};
PAL_API MeshData makePrimitive(Primitive kind);
enum class TextureFormat { rgba8, srgb8Alpha8 };
struct TextureDesc {
    Extent size;
    TextureFormat format = TextureFormat::rgba8;
    Bytes pixels;
};
struct SamplerDesc {
    bool linear = true, repeat = true;
};
struct MaterialDesc {
    bool lit = false;
    Color baseColor{.55f, .55f, .55f, 1};
    float metallic = 0, roughness = .7f;
    Color emissive{0, 0, 0, 0};
    TextureHandle normalMap;
    SamplerDesc sampler;
};
using TargetHandle = Handle<struct TargetTag>;
using TargetDesc = std::variant<NativeSurface, Extent>;
struct Viewport {
    unsigned left{}, bottom{}, width{}, height{};
};
struct RenderView {
    std::optional<Scene> scene;
    std::optional<Entity> camera;
    std::optional<Viewport> viewport;
    TargetHandle target; // Empty selects the default target.
    Color clear{0, 0, 0, 1};
    float exposure = 1;
};
enum class FrameResult { rendered, skipped };
/// Tightly packed RGBA8 pixels in top-to-bottom row order.
struct Image {
    Extent size;
    Bytes rgba;
};
using Readback = std::future<Image>;

/// An owner-thread device. All handles are scoped to its lifetime.
class PAL_API Renderer {
  public:
    virtual ~Renderer() = default;
    static Result<std::unique_ptr<Renderer>> create(RendererConfig config, TargetDesc target);
    virtual GraphicsAPI backend() const noexcept = 0;
    virtual Result<MeshHandle> createMesh(const MeshData&) = 0;
    virtual Result<TextureHandle> createTexture(const TextureDesc&) = 0;
    virtual Result<MaterialHandle> createMaterial(const MaterialDesc&) = 0;
    virtual Result<ModelHandle> loadModel(const std::filesystem::path&) = 0;
    /// Use cmgen KTX1 sky and reflection cubemaps on this device. Empty paths clear the environment.
    virtual Status setEnvironment(const std::filesystem::path&, const std::filesystem::path&, float = 1.f) {
        return fail(ErrorCategory::render, ErrorCode::featureUnavailable, "Environment maps unavailable");
    }
    virtual Status release(ModelHandle) = 0;
    virtual Status release(MeshHandle) = 0;
    virtual Status release(TextureHandle) = 0;
    virtual Status release(MaterialHandle) = 0;
    virtual TargetHandle defaultTarget() const = 0;
    virtual Result<TargetHandle> attach(TargetDesc) = 0;
    virtual Status resize(TargetHandle, Extent) = 0;
    virtual Status detach(TargetHandle) = 0;
    /// Views sharing a target must be consecutive. The first view chooses the frame clear color.
    virtual Result<FrameResult> renderViews(std::span<const RenderView>) = 0;
    /// Submit one view and read RGBA8 pixels. Poll callbacks on the owner thread while waiting.
    Result<Readback> readback(const RenderView& view) { return readbackViews({&view, 1}); }
    /// Capture the composed result of consecutive views on a single target.
    virtual Result<Readback> readbackViews(std::span<const RenderView> views) = 0;
    virtual Status pollCallbacks() = 0;
    virtual void clearScenes() = 0;
};
} // namespace pal
