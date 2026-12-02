#include "resources.h"
#include <algorithm>
#include <filament/IndexBuffer.h>
#include <filament/Material.h>
#include <filament/Texture.h>
#include <filament/TextureSampler.h>
#include <filament/VertexBuffer.h>

namespace pal::gpu {
namespace {
alignas(8) constexpr unsigned char unlitPackage[] = {
#include "unlit.inc"
};
alignas(8) constexpr unsigned char litPackage[] = {
#include "lit.inc"
};
struct Vertex {
    f::math::float3 position;
    f::math::quatf tangent;
    f::math::float2 uv;
};
bool finite(Vec3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }
Vec3 normalized(Vec3 v, Vec3 fallback) {
    float len = std::sqrt(dot(v, v));
    return len > 1e-12f && std::isfinite(len) ? v * (1 / len) : fallback;
}
template <class T> auto upload(std::vector<T> data) {
    auto buffer = std::make_unique<std::vector<T>>(std::move(data));
    f::backend::BufferDescriptor desc(
        buffer->data(), buffer->size() * sizeof(T),
        [](void*, size_t, void* user) { delete static_cast<std::vector<T>*>(user); }, buffer.get());
    buffer.release();
    return desc;
}
} // namespace
Status Resources::init() {
    auto build = [&](const auto& bytes) {
        return own(engine_, f::Material::Builder().package(bytes, sizeof(bytes)).build(engine_));
    };
    unlit_ = build(unlitPackage);
    lit_ = build(litPackage);
    if (!unlit_ || !lit_)
        return failure("Cannot load built-in material packages");
    auto normal = buildTexture(
        {{1, 1}, TextureFormat::rgba8, {std::byte{128}, std::byte{128}, std::byte{255}, std::byte{255}}});
    if (!normal)
        return std::unexpected(normal.error());
    flat_ = std::move(*normal);
    auto material = buildMaterial({});
    if (!material)
        return std::unexpected(material.error());
    neutral = std::move(*material);
    return {};
}
Result<std::shared_ptr<Mesh>> Resources::buildMesh(const MeshData& d) {
    auto n = d.positions.size();
    if (n == 0 || n > UINT32_MAX || d.indices.empty() || d.indices.size() % 3 ||
        d.indices.size() > UINT32_MAX || (!d.normals.empty() && d.normals.size() != n) ||
        (!d.uv.empty() && d.uv.size() != n))
        return invalid("Expected indexed triangles with matching vertex attributes");
    Vec3 lo = d.positions.front(), hi = lo;
    for (auto p : d.positions) {
        if (!finite(p))
            return invalid("Non-finite vertex");
        lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
        hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
    }
    for (auto i : d.indices)
        if (i >= n)
            return invalid("Index exceeds vertex count");
    std::vector<Vec3> normals(n), tangents(n), bitangents(n);
    for (size_t j = 0; j < d.indices.size(); j += 3) {
        auto a = d.indices[j], b = d.indices[j + 1], c = d.indices[j + 2];
        auto e1 = d.positions[b] - d.positions[a], e2 = d.positions[c] - d.positions[a];
        Vec3 normal = cross(e1, e2), tangent{}, bitangent{};
        if (!d.uv.empty()) {
            auto A = d.uv[a], B = d.uv[b], C = d.uv[c];
            float u1 = B.x - A.x, v1 = B.y - A.y, u2 = C.x - A.x, v2 = C.y - A.y, det = u1 * v2 - u2 * v1;
            if (std::abs(det) > 1e-12f) {
                tangent = (e1 * v2 - e2 * v1) * (1 / det);
                bitangent = (e2 * u1 - e1 * u2) * (1 / det);
            }
        }
        for (auto i : {a, b, c}) {
            normals[i] = normals[i] + normal;
            tangents[i] = tangents[i] + tangent;
            bitangents[i] = bitangents[i] + bitangent;
        }
    }
    std::vector<Vertex> vertices(n);
    for (size_t i = 0; i < n; ++i) {
        auto normal = d.normals.empty() ? normals[i] : d.normals[i];
        if (!finite(normal))
            return invalid("Non-finite vertex normal");
        normal = normalized(normal, {0, 1, 0});
        auto axis = std::abs(normal.x) < .9f ? Vec3{1, 0, 0} : Vec3{0, 1, 0};
        auto t = normalized(tangents[i] - normal * dot(tangents[i], normal),
                            normalized(cross(axis, normal), {0, 0, 1}));
        auto b = cross(normal, t);
        if (dot(b, bitangents[i]) < 0)
            b = b * (-1);
        auto uv = d.uv.empty() ? Vec2{} : d.uv[i];
        if (!std::isfinite(uv.x) || !std::isfinite(uv.y))
            return invalid("Non-finite texture coordinates");
        auto p = d.positions[i];
        f::math::mat3f basis(t.x, t.y, t.z, b.x, b.y, b.z, normal.x, normal.y, normal.z);
        vertices[i] = {{p.x, p.y, p.z}, f::math::mat3f::packTangentFrame(basis), {uv.x, uv.y}};
    }
    using VB = f::VertexBuffer;
    auto mesh = std::make_shared<Mesh>();
    mesh->vertices = own(engine_, VB::Builder()
                                      .vertexCount(static_cast<unsigned>(n))
                                      .bufferCount(1)
                                      .attribute(f::VertexAttribute::POSITION, 0, VB::AttributeType::FLOAT3,
                                                 offsetof(Vertex, position), sizeof(Vertex))
                                      .attribute(f::VertexAttribute::TANGENTS, 0, VB::AttributeType::FLOAT4,
                                                 offsetof(Vertex, tangent), sizeof(Vertex))
                                      .attribute(f::VertexAttribute::UV0, 0, VB::AttributeType::FLOAT2,
                                                 offsetof(Vertex, uv), sizeof(Vertex))
                                      .build(engine_));
    mesh->indices = own(engine_, f::IndexBuffer::Builder()
                                     .indexCount(static_cast<unsigned>(d.indices.size()))
                                     .bufferType(f::IndexBuffer::IndexType::UINT)
                                     .build(engine_));
    if (!mesh->vertices || !mesh->indices)
        return failure("Buffer allocation failed");
    mesh->vertices->setBufferAt(engine_, 0, upload(std::move(vertices)));
    mesh->indices->setBuffer(engine_, upload(d.indices));
    mesh->bounds.set({lo.x, lo.y, lo.z}, {hi.x, hi.y, hi.z});
    return mesh;
}
Result<std::shared_ptr<Mesh>> Resources::resolve(const MeshRenderer& component) {
    if (auto* kind = std::get_if<Primitive>(&component.mesh)) {
        auto i = static_cast<unsigned>(*kind);
        if (i >= primitives_.size())
            return invalid("Unknown primitive");
        if (!primitives_[i]) {
            auto data = buildMesh(makePrimitive(*kind));
            if (!data)
                return data;
            primitives_[i] = *data;
        }
        return primitives_[i];
    }
    auto mesh = meshes.get(std::get<MeshHandle>(component.mesh));
    if (!mesh)
        return stale();
    return mesh;
}
Result<std::shared_ptr<f::Texture>> Resources::buildTexture(const TextureDesc& d) {
    auto [w, h] = d.size;
    if (!w || !h || w > f::Texture::getMaxTextureSize(engine_, f::Texture::Sampler::SAMPLER_2D) ||
        h > f::Texture::getMaxTextureSize(engine_, f::Texture::Sampler::SAMPLER_2D) ||
        std::uint64_t(w) * h * 4 != d.pixels.size())
        return invalid("Invalid RGBA8 texture dimensions or payload");
    if (d.format != TextureFormat::rgba8 && d.format != TextureFormat::srgb8Alpha8)
        return invalid("Unsupported texture format");
    auto texture =
        own(engine_, f::Texture::Builder()
                         .width(w)
                         .height(h)
                         .levels(1)
                         .sampler(f::Texture::Sampler::SAMPLER_2D)
                         .format(d.format == TextureFormat::rgba8 ? f::Texture::InternalFormat::RGBA8
                                                                  : f::Texture::InternalFormat::SRGB8_A8)
                         .build(engine_));
    if (!texture)
        return failure("Texture allocation failed");
    auto pixels = std::make_unique<Bytes>(d.pixels);
    f::Texture::PixelBufferDescriptor descriptor(
        pixels->data(), pixels->size(), f::Texture::Format::RGBA, f::Texture::Type::UBYTE,
        [](void*, size_t, void* user) { delete static_cast<Bytes*>(user); }, pixels.get());
    pixels.release();
    texture->setImage(engine_, 0, std::move(descriptor));
    return texture;
}
Result<std::shared_ptr<Material>> Resources::buildMaterial(const MaterialDesc& d) {
    if (!(d.roughness >= 0 && d.roughness <= 1 && d.metallic >= 0 && d.metallic <= 1))
        return invalid("Invalid metallic or roughness");
    auto finiteColor = [](Color c) { return finite({c.r, c.g, c.b}) && std::isfinite(c.a); };
    if (!finiteColor(d.baseColor) || !finiteColor(d.emissive))
        return invalid("Non-finite material color");
    auto material = std::make_shared<Material>();
    material->normal = d.normalMap ? textures.get(d.normalMap) : flat_;
    material->texture = d.normalMap;
    if (!material->normal)
        return stale();
    if (d.normalMap && material->normal->getFormat() != f::Texture::InternalFormat::RGBA8)
        return invalid("Normal maps require linear RGBA8 textures");
    auto& mi = material->instance;
    mi = own(engine_, (d.lit ? lit_ : unlit_)->createInstance());
    if (!mi)
        return failure("Material instance allocation failed");
    auto rgba = [](Color c) { return f::math::float4{c.r, c.g, c.b, c.a}; };
    mi->setParameter("baseColor", rgba(d.baseColor));
    if (d.lit) {
        mi->setParameter("metallic", d.metallic);
        mi->setParameter("roughness", d.roughness);
        mi->setParameter("emissive", rgba(d.emissive));
        using S = f::TextureSampler;
        S sampler(d.sampler.linear ? S::MinFilter::LINEAR : S::MinFilter::NEAREST,
                  d.sampler.linear ? S::MagFilter::LINEAR : S::MagFilter::NEAREST,
                  d.sampler.repeat ? S::WrapMode::REPEAT : S::WrapMode::CLAMP_TO_EDGE);
        mi->setParameter("normalMap", material->normal.get(), sampler);
    }
    return material;
}
Result<MeshHandle> Resources::mesh(const MeshData& d) {
    auto m = buildMesh(d);
    if (!m)
        return std::unexpected(m.error());
    return meshes.put(*m);
}
Result<MaterialHandle> Resources::material(const MaterialDesc& d) {
    auto m = buildMaterial(d);
    if (!m)
        return std::unexpected(m.error());
    return materials.put(*m);
}
Result<TextureHandle> Resources::texture(const TextureDesc& d) {
    auto t = buildTexture(d);
    if (!t)
        return std::unexpected(t.error());
    return textures.put(*t);
}
} // namespace pal::gpu
