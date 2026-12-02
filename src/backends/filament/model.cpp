#include "model.h"
#include "obj.h"
#include "third_party/cgltf.h"
#include <algorithm>
#include <cctype>
#include <charconv>
#include <filament/TransformManager.h>
#include <gltfio/ResourceLoader.h>
#include <gltfio/materials/uberarchive.h>
#include <unordered_map>
#include <filament/RenderableManager.h>

namespace pal::gpu {
Result<ModelHandle> Resources::loadModel(const std::filesystem::path& path) {
    if (!loader_)
        loader_ = std::make_shared<ModelLoader>(engine_);
    auto model = loader_->load(path);
    if (!model)
        return std::unexpected(model.error());
    return models.put(*model);
}
ModelLoader::ModelLoader(f::Engine& engine)
    : engine_(engine),
      materials_(gltf::createUbershaderProvider(&engine, UBERARCHIVE_DEFAULT_DATA, UBERARCHIVE_DEFAULT_SIZE)),
      images_(gltf::createStbProvider(&engine)), ktx_(gltf::createKtx2Provider(&engine)) {
    if (materials_)
        loader_ = gltf::AssetLoader::create({&engine, materials_.get(), nullptr, &engine.getEntityManager()});
}
ModelLoader::~ModelLoader() {
    if (loader_)
        gltf::AssetLoader::destroy(&loader_);
    if (materials_)
        materials_->destroyMaterials();
}
namespace {
// gltfio's synchronous loadResources can succeed even when a texture provider
// rejects an image. Observe each decoder result before publishing the asset.
class CheckedDecoder final : public gltf::TextureProvider {
    TextureProvider& decoder_;
    const std::unordered_map<const void*, std::string>& sources_;
    std::unordered_map<Texture*, std::string> pending_;
    std::string error_;
    void record(std::string_view source, const char* message) {
        if (error_.empty())
            error_ = std::string(source) + ": " + (message ? message : "texture decode failed");
    }

  public:
    CheckedDecoder(TextureProvider& decoder, const std::unordered_map<const void*, std::string>& sources)
        : decoder_(decoder), sources_(sources) {}
    Texture* pushTexture(const uint8_t* data, size_t size, const char* mime, TextureFlags flags) override {
        auto source = sources_.find(data);
        std::string label = source == sources_.end() ? std::string("embedded ") + mime : source->second;
        auto* texture = decoder_.pushTexture(data, size, mime, flags);
        if (texture)
            pending_.emplace(texture, std::move(label));
        else
            record(label, getPushMessage());
        return texture;
    }
    Texture* popTexture() override {
        auto* texture = decoder_.popTexture();
        if (texture) {
            auto source = pending_.extract(texture);
            if (auto* message = getPopMessage())
                record(source.empty() ? "embedded image" : source.mapped(), message);
        }
        return texture;
    }
    void updateQueue() override { decoder_.updateQueue(); }
    void waitForCompletion() override { decoder_.waitForCompletion(); }
    void cancelDecoding() override { decoder_.cancelDecoding(); }
    const char* getPushMessage() const override { return decoder_.getPushMessage(); }
    const char* getPopMessage() const override { return decoder_.getPopMessage(); }
    size_t getPushedCount() const override { return decoder_.getPushedCount(); }
    size_t getPoppedCount() const override { return decoder_.getPoppedCount(); }
    size_t getDecodedCount() const override { return decoder_.getDecodedCount(); }
    std::string finish() {
        waitForCompletion();
        updateQueue();
        while (popTexture()) {
        }
        return error_;
    }
};
// ResourceLoader skips slots without a matching provider without reporting an error.
// This is the borrowed cgltf hierarchy exposed by the pinned gltfio SDK.
Status checkImageSources(const cgltf_data& source, const std::string& path) {
    for (size_t i = 0; i < source.textures_count; ++i) {
        const auto& t = source.textures[i];
        const auto* img = t.webp_image ? t.webp_image : t.basisu_image ? t.basisu_image : t.image;
        if (!img || (!img->uri && !img->buffer_view))
            return fail(ErrorCategory::asset, ErrorCode::invalidArgument, path + ": missing texture source");
        std::string_view uri = img->uri ? img->uri : "";
        std::string_view mime = img->mime_type ? img->mime_type : "";
        if (uri.starts_with("data:")) {
            auto separator = uri.find(';');
            if (separator != uri.npos)
                mime = uri.substr(5, separator - 5);
        }
        bool supported = mime.empty() ? uri.ends_with(".png") || uri.ends_with(".jpg") ||
                                            uri.ends_with(".jpeg") || uri.ends_with(".ktx2")
                                      : mime == "image/png" || mime == "image/jpeg" || mime == "image/ktx2";
        if (!supported)
            return fail(ErrorCategory::asset, ErrorCode::featureUnavailable,
                        path + ": unsupported texture " +
                            (uri.empty() || uri.starts_with("data:") ? "at index " + std::to_string(i)
                                                                     : std::string(uri)),
                        "gltfio");
    }
    return {};
}
Result<std::filesystem::path> localPath(std::string_view uri) {
    if (uri.find(':') != uri.npos || uri.starts_with("//"))
        return invalid("Expected a local glTF resource URI");
    std::u8string decoded;
    for (size_t i = 0; i < uri.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(uri[i]);
        if (c == '%') {
            if (i + 2 >= uri.size())
                return invalid("Truncated glTF URI escape");
            auto first = uri.data() + i + 1;
            auto [end, error] = std::from_chars(first, first + 2, c, 16);
            if (error != std::errc{} || end != first + 2 || !c)
                return invalid("Invalid glTF URI escape");
            i += 2;
        }
        decoded.push_back(static_cast<char8_t>(c));
    }
    return std::filesystem::path(decoded);
}
} // namespace
Result<std::shared_ptr<Model>> ModelLoader::load(const std::filesystem::path& path) {
    if (!loader_ || !images_ || !ktx_)
        return failure("glTF loader initialization failed");
    auto ext = path.extension().string();
    std::ranges::transform(ext, ext.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    auto bytes = ext == ".obj" ? importObj(path) : readFile(path);
    if (!bytes)
        return std::unexpected(bytes.error());
    if (bytes->empty() || bytes->size() > UINT32_MAX)
        return invalid("Invalid glTF file length");
    auto model = std::make_shared<Model>(*this);
    auto* asset = loader_->createAsset(reinterpret_cast<const uint8_t*>(bytes->data()),
                                       static_cast<unsigned>(bytes->size()));
    Bytes{}.swap(*bytes); // createAsset owns its copy of the input.
    if (!asset)
        return invalid("Invalid or unsupported glTF asset");
    model->asset = {asset, [this](auto* a) { loader_->destroyAsset(a); }};
    // Desktop gltfio resolves external geometry through cgltf's filesystem reader.
    // It still accepts explicitly supplied bytes for external image URIs.
    auto utf8 = path.u8string();
    std::string gltfPath(utf8.begin(), utf8.end());
    auto& source = *static_cast<const cgltf_data*>(asset->getSourceAsset());
    if (auto status = checkImageSources(source, gltfPath); !status)
        return std::unexpected(status.error());
    std::unordered_map<const void*, std::string> sources;
    CheckedDecoder images(*images_, sources), ktx(*ktx_, sources);
    gltf::ResourceLoader resources({&engine_, gltfPath.c_str(), true});
    resources.addTextureProvider("image/png", &images);
    resources.addTextureProvider("image/jpeg", &images);
    resources.addTextureProvider("image/ktx2", &ktx);
    for (size_t i = 0; i < asset->getResourceUriCount(); ++i) {
        const char* uri = asset->getResourceUris()[i];
        if (std::string_view(uri).starts_with("data:"))
            continue;
        auto relative = localPath(uri);
        if (!relative)
            return std::unexpected(relative.error());
        auto data = readFile(path.parent_path() / *relative);
        if (!data)
            return std::unexpected(data.error());
        auto buffer = std::make_unique<Bytes>(std::move(*data));
        sources.emplace(buffer->data(), uri);
        gltf::ResourceLoader::BufferDescriptor desc(
            buffer->data(), buffer->size(), [](void*, size_t, void* ptr) { delete static_cast<Bytes*>(ptr); },
            buffer.get());
        buffer.release();
        resources.addResourceData(uri, std::move(desc));
    }
    bool loaded = resources.loadResources(asset);
    auto imageError = images.finish();
    auto ktxError = ktx.finish();
    if (!imageError.empty() || !ktxError.empty())
        return fail(ErrorCategory::asset, ErrorCode::invalidArgument,
                    gltfPath + ": " + (imageError.empty() ? ktxError : imageError), "gltfio");
    if (!loaded)
        return failure("Cannot load buffers or textures: " + gltfPath);
    model->instances.push_back({asset->getInstance(), false});
    return model;
}
Result<size_t> Model::acquire() {
    for (size_t i = 0; i < instances.size(); ++i) {
        if (!instances[i].used) {
            // Placement commits the slot after successful construction.
            return i;
        }
    }
    instances.reserve(instances.size() + 1);
    auto* instance = loader.loader().createInstance(asset.get());
    if (!instance)
        return failure("Cannot instantiate glTF hierarchy");
    instances.push_back({instance, false});
    return instances.size() - 1;
}
Placement::Placement(std::shared_ptr<Model> model, size_t slot, f::Engine& engine, f::Scene& scene,
                     utils::Entity parent)
    : model_(std::move(model)), engine_(engine), scene_(scene), slot_(slot) {
    auto* obj = model_->instances[slot_].object;
    auto& tm = engine_.getTransformManager();

    tm.setParent(tm.getInstance(obj->getRoot()), tm.getInstance(parent));

    // Configure shadows on all imported renderables.
    auto& rm = engine_.getRenderableManager();

    const auto* entities = obj->getEntities();
    const auto count = obj->getEntityCount();

    for (size_t i = 0; i < count; ++i) {
        auto instance = rm.getInstance(entities[i]);

        if (!instance)
            continue;

        rm.setCastShadows(instance, true);
        rm.setReceiveShadows(instance, true);
        rm.setScreenSpaceContactShadows(instance, true);
    }

    scene_.addEntities(entities, count);
    model_->instances[slot_].used = true;
}
Placement::~Placement() {
    auto& instance = model_->instances[slot_];
    auto* obj = instance.object;
    scene_.removeEntities(obj->getEntities(), obj->getEntityCount());
    auto& tm = engine_.getTransformManager();
    tm.setParent(tm.getInstance(obj->getRoot()), {});
    instance.used = false;
}
} // namespace pal::gpu
