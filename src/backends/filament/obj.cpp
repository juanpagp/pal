#include "obj.h"
#include <algorithm>
#include <bit>
#include <cstring>
#include <iomanip>
#include <limits>
#include <locale>
#include <memory>
#include <pal/core/math.h>
#include <sstream>
#include <unordered_map>
#define FAST_OBJ_IMPLEMENTATION
#include "third_party/fast_obj.h"

namespace pal::gpu {
namespace {
auto assetError(std::string text) {
    return fail(ErrorCategory::asset, ErrorCode::invalidArgument, std::move(text), "OBJ");
}
std::string uri(std::string_view input) {
    std::ostringstream result;
    result << std::hex << std::uppercase << std::setfill('0');
    for (unsigned char c : input) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '/' ||
            c == '.' || c == '-' || c == '_' || c == '~')
            result << char(c);
        else
            result << '%' << std::setw(2) << unsigned(c);
    }
    return result.str();
}
std::ostringstream jsonStream() {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out.precision(std::numeric_limits<float>::max_digits10);
    return out;
}
struct Key {
    unsigned p, t, n;
    bool operator==(const Key&) const = default;
};
struct Hash {
    size_t operator()(Key v) const noexcept {
        return size_t(v.p) * 73856093u ^ size_t(v.t) * 19349663u ^ size_t(v.n) * 83492791u;
    }
};
struct Vertex {
    Vec3 position, normal;
    Vec2 uv;
};
static_assert(sizeof(Vertex) == 32 && std::endian::native == std::endian::little);
template <class T> void append(Bytes& bytes, std::span<const T> items) {
    auto data = std::as_bytes(items);
    bytes.insert(bytes.end(), data.begin(), data.end());
}
void word(Bytes& bytes, uint32_t value) { append(bytes, std::span<const uint32_t>(&value, 1)); }
struct Part {
    size_t vertices, indices, offset;
    Vec3 lo, hi;
    unsigned material;
    bool normals, uv;
};
struct Document {
    Bytes binary;
    std::vector<Part> parts;
};

// Keep transient indexing and tangent-generation jobs bounded on large models.
Status geometry(const fastObjMesh& obj, Document& doc) {
    unsigned face = 0;
    size_t offset = 0;
    while (face < obj.face_count) {
        unsigned material = obj.face_materials[face];
        std::vector<uint32_t> indices;
        std::vector<Vertex> vertices;
        std::unordered_map<Key, uint32_t, Hash> unique;
        bool normals = true, uv = true;
        Vec3 lo{}, hi{};
        do {
            auto count = obj.face_vertices[face++];
            if (count < 3 || offset + count > obj.index_count)
                return assetError("Expected polygon faces in OBJ");
            uint32_t first = 0, previous = 0;
            for (unsigned i = 0; i < count; ++i) {
                auto [p, t, n] = obj.indices[offset++];
                if (!p || p >= obj.position_count || t >= obj.texcoord_count || n >= obj.normal_count)
                    return assetError("OBJ face refers to an invalid vertex attribute");
                auto [it, added] = unique.try_emplace(Key{p, t, n}, static_cast<uint32_t>(vertices.size()));
                if (added) {
                    const float* pos = obj.positions + size_t(p) * 3;
                    const float* normal = obj.normals + size_t(n) * 3;
                    const float* tex = obj.texcoords + size_t(t) * 2;
                    Vertex v{
                        {pos[0], pos[1], pos[2]}, {normal[0], normal[1], normal[2]}, {tex[0], 1 - tex[1]}};
                    if (vertices.empty())
                        lo = hi = v.position;
                    lo = {std::min(lo.x, pos[0]), std::min(lo.y, pos[1]), std::min(lo.z, pos[2])};
                    hi = {std::max(hi.x, pos[0]), std::max(hi.y, pos[1]), std::max(hi.z, pos[2])};
                    vertices.push_back(v);
                    normals &= n != 0;
                    uv &= t != 0;
                }
                auto index = it->second;
                if (!i)
                    first = index;
                if (i >= 2)
                    indices.insert(indices.end(), {first, previous, index});
                previous = index;
            }
        } while (face < obj.face_count && obj.face_materials[face] == material && vertices.size() < 65536);
        doc.parts.push_back(
            {vertices.size(), indices.size(), doc.binary.size(), lo, hi, material, normals, uv});
        append(doc.binary, std::span<const Vertex>(vertices));
        append(doc.binary, std::span<const uint32_t>(indices));
        if (doc.binary.size() > UINT32_MAX)
            return assetError("OBJ exceeds the GLB geometry limit");
    }
    if (offset != obj.index_count)
        return assetError("Incomplete face in OBJ");
    return {};
}
void vectorJson(std::ostream& out, Vec3 v) { out << '[' << v.x << ',' << v.y << ',' << v.z << ']'; }
std::string meshJson(const Document& doc) {
    auto views = jsonStream(), accessors = jsonStream(), primitives = jsonStream();
    unsigned accessor = 0;
    for (size_t i = 0; i < doc.parts.size(); ++i) {
        const auto& p = doc.parts[i];
        if (i) {
            views << ',';
            accessors << ',';
            primitives << ',';
        }
        auto vb = p.vertices * sizeof(Vertex);
        views << "{\"buffer\":0,\"byteOffset\":" << p.offset << ",\"byteLength\":" << vb
              << ",\"byteStride\":32},"
              << "{\"buffer\":0,\"byteOffset\":" << p.offset + vb << ",\"byteLength\":" << p.indices * 4
              << "}";
        auto attribute = [&](unsigned offset, const char* type) {
            accessors << "{\"bufferView\":" << 2 * i << ",\"byteOffset\":" << offset
                      << ",\"componentType\":5126,\"count\":" << p.vertices << ",\"type\":\"" << type << "\"";
            return accessor++;
        };
        primitives << "{\"attributes\":{\"POSITION\":" << attribute(0, "VEC3");
        accessors << ",\"min\":";
        vectorJson(accessors, p.lo);
        accessors << ",\"max\":";
        vectorJson(accessors, p.hi);
        accessors << '}';
        if (p.normals) {
            accessors << ',';
            primitives << ",\"NORMAL\":" << attribute(12, "VEC3");
            accessors << '}';
        }
        if (p.uv) {
            accessors << ',';
            primitives << ",\"TEXCOORD_0\":" << attribute(24, "VEC2");
            accessors << '}';
        }
        primitives << "},\"indices\":" << accessor++ << ",\"material\":" << p.material << '}';
        accessors << ",{\"bufferView\":" << 2 * i + 1 << ",\"componentType\":5125,\"count\":" << p.indices
                  << ",\"type\":\"SCALAR\"}";
    }
    return "\"bufferViews\":[" + views.str() + "],\"accessors\":[" + accessors.str() +
           "],\"meshes\":[{\"primitives\":[" + primitives.str() + "]}]";
}
std::string materials(const fastObjMesh& obj, const std::filesystem::path& path) {
    auto out = jsonStream();
    out << "\"extensionsUsed\":[\"KHR_materials_specular\"],\"materials\":[";
    if (!obj.material_count)
        out << "{\"pbrMetallicRoughness\":{\"metallicFactor\":0}}";
    for (unsigned i = 0; i < obj.material_count; ++i) {
        auto& m = obj.materials[i];
        if (i)
            out << ',';
        out << "{\"doubleSided\":true,\"alphaMode\":\""
            << (m.d < 1    ? "BLEND"
                : m.map_Kd ? "MASK"
                           : "OPAQUE")
            << "\",\"pbrMetallicRoughness\":{\"metallicFactor\":0,\"roughnessFactor\":"
            << std::clamp(std::sqrt(2.f / (std::max(0.f, m.Ns) + 2)), .04f, 1.f) << ",\"baseColorFactor\":["
            << m.Kd[0] << ',' << m.Kd[1] << ',' << m.Kd[2] << ',' << std::clamp(m.d, 0.f, 1.f) << ']';
        if (m.map_Kd)
            out << ",\"baseColorTexture\":{\"index\":" << m.map_Kd - 1 << '}';
        out << "},\"emissiveFactor\":[" << m.Ke[0] << ',' << m.Ke[1] << ',' << m.Ke[2] << ']';
        if (m.map_Ks)
            out << ",\"extensions\":{\"KHR_materials_specular\":{\"specularColorTexture\":{\"index\":"
                << m.map_Ks - 1 << "}}}";
        if (m.map_Ke)
            out << ",\"emissiveTexture\":{\"index\":" << m.map_Ke - 1 << '}';
        if (m.map_bump)
            out << ",\"normalTexture\":{\"index\":" << m.map_bump - 1 << '}';
        out << '}';
    }
    out << ']';
    if (obj.texture_count > 1) {
        out << ",\"images\":[";
        for (unsigned i = 1; i < obj.texture_count; ++i) {
            auto resolved = std::filesystem::path(obj.textures[i].path);
            auto relative =
                resolved.lexically_relative(path.parent_path().empty() ? "." : path.parent_path());
            if (i > 1)
                out << ',';
            out << "{\"uri\":\"" << uri(relative.generic_string()) << "\"}";
        }
        out << "],\"textures\":[";
        for (unsigned i = 1; i < obj.texture_count; ++i) {
            if (i > 1)
                out << ',';
            out << "{\"source\":" << i - 1 << '}';
        }
        out << ']';
    }
    return out.str();
}
} // namespace
Result<Bytes> importObj(const std::filesystem::path& path) {
    auto full = std::filesystem::absolute(path);
    std::unique_ptr<fastObjMesh, decltype(&fast_obj_destroy)> obj(fast_obj_read(full.string().c_str()),
                                                                  fast_obj_destroy);
    if (!obj || !obj->face_count)
        return assetError("Cannot load OBJ geometry from " + path.string());
    for (unsigned i = 0; i < obj->material_count; ++i)
        if (obj->materials[i].fallback)
            return assetError("Missing OBJ material: " + std::string(obj->materials[i].name));
    Document doc;
    if (auto status = geometry(*obj, doc); !status)
        return std::unexpected(status.error());
    auto json = "{\"asset\":{\"version\":\"2.0\"},\"scene\":0,\"scenes\":[{\"nodes\":[0]}],\"nodes\":[{"
                "\"mesh\":0}],\"buffers\":[{\"byteLength\":" +
                std::to_string(doc.binary.size()) + "}]," + meshJson(doc) + "," + materials(*obj, full) + "}";
    obj.reset();
    json.resize((json.size() + 3) & ~size_t(3), ' ');
    size_t size = 28 + json.size() + doc.binary.size();
    if (size > UINT32_MAX)
        return assetError("OBJ exceeds the GLB size limit");
    Bytes result;
    result.reserve(size);
    word(result, 0x46546c67);
    word(result, 2);
    word(result, static_cast<uint32_t>(size));
    word(result, static_cast<uint32_t>(json.size()));
    word(result, 0x4e4f534a);
    append(result, std::span<const char>(json));
    word(result, static_cast<uint32_t>(doc.binary.size()));
    word(result, 0x004e4942);
    append(result, std::span<const std::byte>(doc.binary));
    return result;
}
} // namespace pal::gpu
