#include <pal/render/renderer.h>
namespace pal {
MeshData makePrimitive(Primitive kind) {
    MeshData mesh;
    auto face = [&](Vec3 normal, Vec3 right, Vec3 up, Vec3 center) {
        auto base = static_cast<std::uint32_t>(mesh.positions.size());
        for (Vec2 uv : {Vec2{0, 0}, {1, 0}, {1, 1}, {0, 1}}) {
            mesh.positions.push_back(center + right * (uv.x - .5f) + up * (uv.y - .5f));
            mesh.normals.push_back(normal);
            mesh.uv.push_back(uv);
        }
        for (unsigned i : {0u, 1u, 2u, 0u, 2u, 3u})
            mesh.indices.push_back(base + i);
    };
    if (kind == Primitive::plane)
        face({0, 1, 0}, {1, 0, 0}, {0, 0, -1}, {});
    else if (kind == Primitive::cube) {
        for (Vec3 n : {Vec3{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}) {
            Vec3 right = std::abs(n.y) > .5f ? Vec3{1, 0, 0} : cross({0, 1, 0}, n);
            face(n, right, cross(n, right), n * .5f);
        }
    } else {
        constexpr unsigned rings = 16, segments = 32;
        for (unsigned y = 0; y <= rings; ++y) {
            for (unsigned x = 0; x <= segments; ++x) {
                Vec2 uv{float(x) / segments, float(y) / rings};
                float latitude = uv.y * std::numbers::pi_v<float>,
                      longitude = uv.x * 2 * std::numbers::pi_v<float>;
                Vec3 n{std::sin(latitude) * std::cos(longitude), std::cos(latitude),
                       std::sin(latitude) * std::sin(longitude)};
                mesh.positions.push_back(n * .5f);
                mesh.normals.push_back(n);
                mesh.uv.push_back(uv);
                if (x == segments || y == rings)
                    continue;
                auto i = y * (segments + 1) + x;
                if (y > 0)
                    mesh.indices.insert(mesh.indices.end(), {i, i + 1, i + segments + 1});
                if (y + 1 < rings)
                    mesh.indices.insert(mesh.indices.end(), {i + 1, i + segments + 2, i + segments + 1});
            }
        }
    }
    return mesh;
}
#ifndef PAL_HAS_FILAMENT
Result<std::unique_ptr<Renderer>> Renderer::create(RendererConfig, TargetDesc) {
    return fail(ErrorCategory::render, ErrorCode::featureUnavailable, "PAL was built with graphics disabled");
}
#endif
} // namespace pal
