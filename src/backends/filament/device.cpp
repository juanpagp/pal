#include "../../render/frame.h"
#include "mirror.h"
#include <algorithm>
#include <atomic>
#include <bit>
#include <cstring>
#include <filament/Fence.h>
#include <filament/IndirectLight.h>
#include <filament/Renderer.h>
#include <filament/Skybox.h>
#include <filament/Texture.h>
#include <ktxreader/Ktx1Reader.h>
#include <pal/interop/native.h>
#include <unordered_set>
#ifdef __linux__
#include <X11/Xlib.h>
#undef Status
#undef None
#endif

namespace pal::gpu {
#ifdef PAL_HAS_VULKAN
Status probeVulkan();
#endif
namespace {
struct Target {
    TargetDesc desc;
    Extent size;
    std::shared_ptr<f::SwapChain> swap;
};
// cmgen KTX1 RGB_10_11_11_REV cubes. Validate the serialized spans before
// constructing Filament's bundle, which expects a complete trusted file.
bool cmgenCube(std::span<const std::byte> bytes, uint32_t limit) {
    constexpr unsigned char magic[]{0xab, 'K', 'T', 'X', ' ', '1', '1', 0xbb, 13, 10, 26, 10};
    if (bytes.size() < 64 || bytes.size() > UINT32_MAX || std::memcmp(bytes.data(), magic, sizeof magic))
        return false;
    auto word = [&](size_t offset) {
        uint32_t value;
        std::memcpy(&value, bytes.data() + offset, 4);
        return value;
    };
    uint32_t width = word(36), levels = word(56);
    if (word(12) != 0x04030201 || word(16) != 0x8c3a || word(20) != 1 || word(24) != 0x1907 ||
        word(28) != 0x8c3a || word(32) != 0x8c3a || !width || width > limit || word(40) != width ||
        word(44) || word(48) || word(52) != 6 || !levels ||
        levels > static_cast<uint32_t>(std::bit_width(width)))
        return false;
    size_t cursor = 64, metadataEnd = cursor + size_t(word(60));
    if (metadataEnd > bytes.size())
        return false;
    while (cursor < metadataEnd) {
        if (metadataEnd - cursor < 4)
            return false;
        size_t length = word(cursor);
        cursor += 4;
        size_t padded = (length + 3) & ~size_t(3);
        if (padded > metadataEnd - cursor || !std::memchr(bytes.data() + cursor, 0, length))
            return false;
        cursor += padded;
    }
    for (uint32_t level = 0; level < levels; ++level) {
        uint64_t face = uint64_t(width) * width * 4;
        if (bytes.size() - cursor < 4 || word(cursor) != face || face * 6 > bytes.size() - cursor - 4)
            return false;
        cursor += 4 + face * 6;
        width = std::max(1u, width / 2);
    }
    return cursor == bytes.size();
}
struct Capture {
    Image image;
    std::promise<Image> promise;
    static void done(void*, size_t, void* user) {
        std::unique_ptr<Capture> state(static_cast<Capture*>(user));
        state->promise.set_value(std::move(state->image));
    }
};
using EnginePtr = std::unique_ptr<f::Engine, void (*)(f::Engine*)>;
class Device final : public Renderer {
    EnginePtr engine_;
    std::shared_ptr<f::Renderer> renderer_;
    Resources resources_;
    Pool<TargetHandle, Target> targets_;
    TargetHandle default_;
    struct Environment {
        std::shared_ptr<f::Texture> skyMap, reflections;
        std::shared_ptr<f::Skybox> sky;
        std::shared_ptr<f::IndirectLight> light;
    } environment_;
    struct ViewMirror {
        TargetHandle target;
        std::unique_ptr<Mirror> mirror;
    };
    std::vector<ViewMirror> mirrors_;

    bool failed_{};
    template <class Fn> auto submit(Fn&& fn) -> decltype(fn()) {
        if (failed_ || engine_->hasUnrecoverableFailure())
            return failure("Rendering device lost");
        try {
            return fn();
        } catch (const std::bad_alloc&) {
            throw;
        } catch (const std::exception& e) {
            return failure(e.what());
        }
    }
    Status validateSize(Extent size) const {
        auto limit = f::Texture::getMaxTextureSize(*engine_, f::Texture::Sampler::SAMPLER_2D);
        if (size.width > limit || size.height > limit)
            return invalid("Target exceeds the device texture limit");
        return {};
    }
    Result<FrameResult> draw(std::span<const RenderView> views, std::unique_ptr<Capture>* capture) {
        if (auto status = pollCallbacks(); !status)
            return std::unexpected(status.error());
        struct Batch {
            std::shared_ptr<Target> target;
            size_t first, end;
        };
        std::vector<Batch> batches;
        std::unordered_set<const Target*> used;
        for (size_t i = 0; i < views.size(); ++i) {
            const auto& view = views[i];
            auto t = targets_.get(view.target ? view.target : default_);
            if (!t || !t->swap)
                return stale();
            if (batches.empty() || batches.back().target != t) {
                if (!used.insert(t.get()).second)
                    return invalid("Group views by target");
                batches.push_back({t, i, i});
            }
            batches.back().end = i + 1;
            if (!t->size.width || !t->size.height) {
                if (i < mirrors_.size())
                    mirrors_[i] = {};
                continue;
            }
            auto vp = view.viewport.value_or(Viewport{0, 0, t->size.width, t->size.height});
            if (!vp.width || !vp.height || std::uint64_t(vp.left) + vp.width > t->size.width ||
                std::uint64_t(vp.bottom) + vp.height > t->size.height)
                return invalid("Viewport outside target");
            if (mirrors_.size() <= i)
                mirrors_.resize(i + 1);
            auto handle = view.target ? view.target : default_;
            if (mirrors_[i].target != handle)
                mirrors_[i] = {handle, nullptr};
            if (!mirrors_[i].mirror)
                mirrors_[i].mirror = std::make_unique<Mirror>(*engine_, resources_);
            if (auto s =
                    mirrors_[i].mirror->prepare(view, vp, environment_.sky.get(), environment_.light.get());
                !s)
                return std::unexpected(s.error());
        }
        mirrors_.resize(views.size());
        FrameResult result = FrameResult::skipped;
        for (auto& batch : batches) {
            auto& t = *batch.target;
            if (!t.size.width || !t.size.height)
                continue;
            auto c = views[batch.first].clear;
            renderer_->setClearOptions({.clearColor = {c.r, c.g, c.b, c.a}, .clear = true});
            auto frame = detail::submitFrame(
                failed_, [&] { return engine_->hasUnrecoverableFailure(); },
                [&] { return renderer_->beginFrame(t.swap.get()); },
                [&] {
                    for (size_t i = batch.first; i < batch.end; ++i)
                        renderer_->render(mirrors_[i].mirror->view());
                    if (capture) {
                        auto* state = capture->get();
                        auto& image = state->image;
                        f::backend::PixelBufferDescriptor desc(
                            image.rgba.data(), image.rgba.size(), f::backend::PixelDataFormat::RGBA,
                            f::backend::PixelDataType::UBYTE, Capture::done, state);
                        capture->release();
                        renderer_->readPixels(0, 0, t.size.width, t.size.height, std::move(desc));
                    }
                },
                [&] { renderer_->endFrame(); });
            if (!frame)
                return std::unexpected(frame.error());
            if (*frame == FrameResult::rendered)
                result = *frame;
        }
        return result;
    }

  public:
    Device(EnginePtr engine, std::uint64_t id)
        : engine_(std::move(engine)), renderer_(own(*engine_, engine_->createRenderer())),
          resources_(*engine_, id), targets_(id) {}
    ~Device() override {
        mirrors_.clear();
        try {
            engine_->flushAndWait();
        } catch (const std::exception& error) {
            // Engine destruction still drains its command queue and releases callbacks.
            log(LogLevel::error, error.what());
        }
    }
    Status init(TargetDesc desc, bool vsync) {
        if (!renderer_)
            return failure("Cannot create Filament renderer");
        if (!vsync || std::holds_alternative<Extent>(desc))
            renderer_->setDisplayInfo({.refreshRate = 0});
        auto target = attach(desc);
        if (!target)
            return std::unexpected(target.error());
        default_ = *target;
        return resources_.init();
    }
    GraphicsAPI backend() const noexcept override {
        return engine_->getBackend() == f::Engine::Backend::VULKAN ? GraphicsAPI::Vulkan
                                                                   : GraphicsAPI::OpenGL;
    }
    Result<MeshHandle> createMesh(const MeshData& d) override {
        return submit([&] { return resources_.mesh(d); });
    }
    Result<TextureHandle> createTexture(const TextureDesc& d) override {
        return submit([&] { return resources_.texture(d); });
    }
    Result<MaterialHandle> createMaterial(const MaterialDesc& d) override {
        return submit([&] { return resources_.material(d); });
    }
    Result<ModelHandle> loadModel(const std::filesystem::path& path) override {
        return submit([&] { return resources_.loadModel(path); });
    }
    Status setEnvironment(const std::filesystem::path& skyPath, const std::filesystem::path& iblPath,
                          float intensity) override {
        return submit([&]() -> Status {
            Environment next;
            if (skyPath.empty() != iblPath.empty() || !(intensity >= 0 && std::isfinite(intensity)))
                return invalid("Expected both environment cubemaps and a finite nonnegative intensity");
            if (!skyPath.empty()) {
                f::math::float3 sh[9]{};
                auto load = [&](const std::filesystem::path& path,
                                bool reflections) -> Result<std::shared_ptr<f::Texture>> {
                    auto data = readFile(path);
                    if (!data)
                        return std::unexpected(data.error());
                    if (!cmgenCube(*data, f::Texture::getMaxTextureSize(
                                              *engine_, f::Texture::Sampler::SAMPLER_CUBEMAP)))
                        return invalid("Expected a complete cmgen packed HDR KTX1 cubemap: " + path.string());
                    auto bundle = std::make_unique<image::Ktx1Bundle>(
                        reinterpret_cast<const uint8_t*>(data->data()), static_cast<uint32_t>(data->size()));
                    if (!bundle->isCubemap() || bundle->getArrayLength() != 1 ||
                        bundle->getInfo().pixelWidth != bundle->getInfo().pixelHeight)
                        return invalid("Expected a square KTX1 cubemap");
                    if (reflections && !bundle->getSphericalHarmonics(sh))
                        return invalid("Reflection cubemap lacks cmgen spherical harmonics");
                    auto* texture =
                        ktxreader::Ktx1Reader::createTexture(engine_.get(), bundle.release(), false);
                    if (!texture)
                        return failure("Cannot create environment texture");
                    return own(*engine_, texture);
                };
                auto sky = load(skyPath, false);
                if (!sky)
                    return std::unexpected(sky.error());
                next.skyMap = std::move(*sky);
                auto reflections = load(iblPath, true);
                if (!reflections)
                    return std::unexpected(reflections.error());
                next.reflections = std::move(*reflections);
                next.sky = own(
                    *engine_,
                    f::Skybox::Builder().environment(next.skyMap.get()).intensity(intensity).build(*engine_));
                next.light = own(*engine_, f::IndirectLight::Builder()
                                               .reflections(next.reflections.get())
                                               .irradiance(3, sh)
                                               .intensity(intensity)
                                               .build(*engine_));
                if (!next.sky || !next.light)
                    return failure("Cannot create environment lighting");
            }
            clearScenes();
            std::swap(environment_, next);
            return {};
        });
    }
    Status release(ModelHandle h) override { return resources_.models.release(h); }
    Status release(MeshHandle h) override { return resources_.meshes.release(h); }
    Status release(TextureHandle h) override { return resources_.textures.release(h); }
    Status release(MaterialHandle h) override { return resources_.materials.release(h); }
    TargetHandle defaultTarget() const override { return default_; }
    Result<TargetHandle> attach(TargetDesc desc) override {
        return submit([&] { return makeTarget(desc); });
    }
    Result<TargetHandle> makeTarget(TargetDesc desc) {
        auto target = std::make_shared<Target>();
        target->desc = desc;
        constexpr auto flags = f::SwapChain::CONFIG_READABLE;
        if (auto* s = std::get_if<NativeSurface>(&desc)) {
            if (!s->valid())
                return invalid("Empty native surface");
#ifdef __linux__
            bool supported = interop::SurfaceAccess::isX11(*s);
#elif defined(_WIN32)
            bool supported = interop::SurfaceAccess::isWin32(*s);
#else
            bool supported = false;
#endif
            if (!supported)
                return fail(ErrorCategory::render, ErrorCode::featureUnavailable,
                            "Incompatible native surface tag", "Filament");
            target->size = s->size();
            if (auto valid = validateSize(target->size); !valid)
                return std::unexpected(valid.error());
            target->swap = own(*engine_, engine_->createSwapChain(interop::SurfaceAccess::handle(*s), flags));
        } else {
            target->size = std::get<Extent>(desc);
            if (auto valid = validateSize(target->size); !valid)
                return std::unexpected(valid.error());
            if (!target->size.width || !target->size.height)
                return invalid("Empty offscreen dimensions");
            target->swap =
                own(*engine_, engine_->createSwapChain(target->size.width, target->size.height, flags));
        }
        if (!target->swap)
            return failure("Cannot create swapchain");
        return targets_.put(target);
    }
    Status resize(TargetHandle handle, Extent size) override {
        return submit([&] { return resizeTarget(handle, size); });
    }
    Status resizeTarget(TargetHandle handle, Extent size) {
        auto target = targets_.get(handle);
        if (!target || !target->swap)
            return stale();
        if (auto s = validateSize(size); !s)
            return s;
        if (target->size == size)
            return {};
        if (std::holds_alternative<Extent>(target->desc) && size.width && size.height) {
            auto next = own(*engine_,
                            engine_->createSwapChain(size.width, size.height, f::SwapChain::CONFIG_READABLE));
            if (!next)
                return failure("Cannot resize offscreen target");
            target->swap = std::move(next);
        }
        target->size = size;
        return {};
    }
    Status detach(TargetHandle h) override {
        auto target = targets_.get(h);
        if (!target)
            return stale();
        return submit([&]() -> Status {
            for (auto& slot : mirrors_)
                if (slot.target == h)
                    slot = {};
            target->swap.reset();
            // Keep the generation reserved until the barrier succeeds. A pending
            // detach accepts only another detach; terminal loss requires teardown.
            if (!engine_->flushAndWait(f::Fence::WAIT_FOR_EVER) || engine_->hasUnrecoverableFailure())
                return failure("Target detach barrier failed");
            return targets_.release(h);
        });
    }
    Result<FrameResult> renderViews(std::span<const RenderView> views) override {
        return submit([&] { return draw(views, nullptr); });
    }
    Result<Readback> readbackViews(std::span<const RenderView> views) override {
        if (views.empty())
            return invalid("Readback requires at least one view");
        auto handle = views.front().target ? views.front().target : default_;
        for (const auto& view : views)
            if ((view.target ? view.target : default_) != handle)
                return invalid("Readback requires a single target");
        auto target = targets_.get(handle);
        if (!target || !target->swap)
            return stale();
        auto capture = std::make_unique<Capture>();
        capture->image.size = target->size;
        capture->image.rgba.resize(size_t(target->size.width) * target->size.height * 4);
        auto future = capture->promise.get_future();
        auto result = submit([&] { return draw(views, &capture); });
        if (!result)
            return std::unexpected(result.error());
        if (*result == FrameResult::skipped)
            return fail(ErrorCategory::render, ErrorCode::busy, "Frame unavailable for readback");
        // GL readPixels uses a fence serviced by a later driver tick. A one-shot
        // offscreen capture has no next frame. Queue GPU completion on the driver
        // thread with zero wait on this thread, then deliver the callback via poll.
        auto dispatched = submit([&]() -> Status {
            if (backend() == GraphicsAPI::OpenGL)
                engine_->flushAndWait(0);
            else
                engine_->flush();
            return {};
        });
        if (!dispatched)
            return std::unexpected(dispatched.error());
        return future;
    }
    Status pollCallbacks() override {
        return submit([&]() -> Status {
            engine_->pumpMessageQueues();
            engine_->flush();
            return {};
        });
    }
    void clearScenes() override { mirrors_.clear(); }
};
} // namespace
} // namespace pal::gpu
namespace pal {
Result<std::unique_ptr<Renderer>> Renderer::create(RendererConfig c, TargetDesc target) {
    bool vulkan = false;
#ifdef PAL_HAS_VULKAN
    vulkan = c.backend == GraphicsAPI::Vulkan;
    if (vulkan) {
        auto probe = gpu::probeVulkan();
        if (!probe)
            return std::unexpected(probe.error());
    }
#endif
    if (!vulkan && c.backend != GraphicsAPI::Auto && c.backend != GraphicsAPI::OpenGL)
        return fail(ErrorCategory::render, ErrorCode::featureUnavailable,
                    "Requested graphics API unavailable in this PAL build", "Filament");
#ifdef __linux__
    // The SDK implements desktop OpenGL through GLX, including offscreen pbuffers.
    if (!vulkan || std::holds_alternative<NativeSurface>(target)) {
        auto* display = XOpenDisplay(nullptr);
        if (!display)
            return fail(ErrorCategory::render, ErrorCode::featureUnavailable,
                        "This target requires a reachable X11 display", "X11");
        XCloseDisplay(display);
    }
#endif
    try {
        gpu::EnginePtr engine(filament::Engine::create(vulkan ? filament::Engine::Backend::VULKAN
                                                              : filament::Engine::Backend::OPENGL),
                              [](filament::Engine* e) { filament::Engine::destroy(&e); });
        if (!engine)
            return gpu::failure("Filament engine initialization failed");
        static std::atomic_uint64_t next{1};
        auto device = std::make_unique<gpu::Device>(std::move(engine), next.fetch_add(1));
        if (auto status = device->init(target, c.vsync); !status)
            return std::unexpected(status.error());
        return device;
    } catch (const std::bad_alloc&) {
        throw;
    } catch (const std::exception& e) {
        return gpu::failure(e.what());
    }
}
} // namespace pal
