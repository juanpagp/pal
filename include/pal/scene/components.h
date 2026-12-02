#pragma once
#include <pal/core/handle.h>
#include <pal/core/math.h>
#include <variant>

namespace pal {
struct Camera {
    Radians verticalFov = radians({60});
    float nearPlane = .1f, farPlane = 1000;
    std::optional<float> aspect;
    bool orthographic = false;
    float orthographicHeight = 10;
};
enum class Primitive { plane, cube, sphere };
namespace mesh {
inline constexpr auto PLANE = Primitive::plane, CUBE = Primitive::cube, SPHERE = Primitive::sphere;
}
struct ModelRenderer {
    ModelHandle model;
};
struct MeshRenderer {
    std::variant<Primitive, MeshHandle> mesh = Primitive::plane;
    MaterialHandle material{};
};
struct DirectionalLight {
    Color color{1, 1, 1, 1};
    float intensity = 100000;
};
struct PointLight {
    Color color{1, 1, 1, 1};
    float intensity = 1000, radius = 10;
};
struct SpotLight : PointLight {
    Radians inner = radians({20}), outer = radians({30});
};
struct Visibility {
    bool visible = true;
};
} // namespace pal
