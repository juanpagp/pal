#include <pal/core/math.h>

#include <algorithm>
#include <ostream>

namespace pal {
namespace {
Vec3 column(const Mat4& m, int i) { return {m(0, i), m(1, i), m(2, i)}; }
bool affine(const Mat4& m) {
    return std::ranges::all_of(m.data, [](float x) { return std::isfinite(x); }) && m(3, 0) == 0 &&
           m(3, 1) == 0 && m(3, 2) == 0 && m(3, 3) == 1;
}
Quat fromBasis(Vec3 x, Vec3 y, Vec3 z) {
    // Extract the largest quaternion component first, including half-turn rotations.
    if (float trace = x.x + y.y + z.z; trace > 0) {
        float s = 2 * std::sqrt(1 + trace);
        return {(y.z - z.y) / s, (z.x - x.z) / s, (x.y - y.x) / s, s / 4};
    } else if (x.x > y.y && x.x > z.z) {
        float s = 2 * std::sqrt(1 + x.x - y.y - z.z);
        return {s / 4, (y.x + x.y) / s, (z.x + x.z) / s, (y.z - z.y) / s};
    } else if (y.y > z.z) {
        float s = 2 * std::sqrt(1 + y.y - x.x - z.z);
        return {(x.y + y.x) / s, s / 4, (z.y + y.z) / s, (z.x - x.z) / s};
    } else {
        float s = 2 * std::sqrt(1 + z.z - x.x - y.y);
        return {(x.z + z.x) / s, (y.z + z.y) / s, s / 4, (x.y - y.x) / s};
    }
}
} // namespace

Result<Mat4> inverseAffine(const Mat4& m) {
    if (!affine(m))
        return fail(ErrorCategory::core, ErrorCode::invalidArgument, "Expected a finite affine matrix");
    Vec3 a = column(m, 0), b = column(m, 1), c = column(m, 2), offset = column(m, 3);
    std::array<Vec3, 3> rows{cross(b, c), cross(c, a), cross(a, b)};
    float det = dot(a, rows[0]);
    if (det == 0 || !std::isfinite(det))
        return fail(ErrorCategory::core, ErrorCode::invalidArgument, "Singular affine transform");
    Mat4 result;
    for (int i = 0; i < 3; ++i) {
        auto row = rows[i] * (1 / det);
        result(i, 0) = row.x;
        result(i, 1) = row.y;
        result(i, 2) = row.z;
        result(i, 3) = -dot(row, offset);
    }
    if (!affine(result))
        return fail(ErrorCategory::core, ErrorCode::invalidArgument, "Unrepresentable inverse transform");
    return result;
}
Result<Transform> Transform::fromMatrix(const Mat4& m) {
    if (!affine(m))
        return fail(ErrorCategory::core, ErrorCode::invalidArgument, "Expected a finite affine matrix");
    Vec3 x = column(m, 0), y = column(m, 1), z = column(m, 2);
    Vec3 scale{std::hypot(x.x, x.y, x.z), std::hypot(y.x, y.y, y.z), std::hypot(z.x, z.y, z.z)};
    if (scale.x == 0 || scale.y == 0 || scale.z == 0)
        return fail(ErrorCategory::core, ErrorCode::invalidArgument, "Singular TRS decomposition");
    x = x * (1 / scale.x);
    y = y * (1 / scale.y);
    z = z * (1 / scale.z);
    if (dot(x, cross(y, z)) < 0) {
        scale.x = -scale.x;
        x = x * (-1);
    }
    constexpr float tolerance = 1e-5f;
    if (!(std::abs(dot(x, y)) < tolerance && std::abs(dot(x, z)) < tolerance &&
          std::abs(dot(y, z)) < tolerance && std::abs(dot(x, cross(y, z)) - 1) < tolerance))
        return fail(ErrorCategory::core, ErrorCode::invalidArgument,
                    "Sheared matrix cannot be represented as TRS");
    return Transform{column(m, 3), fromBasis(x, y, z), scale};
}
Mat4 operator*(const Mat4& a, const Mat4& b) {
    Mat4 result{};
    result.data.fill(0);
    for (int col = 0; col < 4; ++col)
        for (int row = 0; row < 4; ++row)
            for (int k = 0; k < 4; ++k)
                result(row, col) += a(row, k) * b(k, col);
    return result;
}
Vec3 transformPoint(const Mat4& m, Vec3 p) {
    auto coord = [&](int r) { return m(r, 0) * p.x + m(r, 1) * p.y + m(r, 2) * p.z + m(r, 3); };
    float w = coord(3);
    return {coord(0) / w, coord(1) / w, coord(2) / w};
}
Mat4 Transform::matrix() const {
    auto [x, y, z, w] = rotation;
    float norm = x * x + y * y + z * z + w * w;
    float s = norm > 0 ? 2 / norm : 0;
    return {{scale.x * (1 - s * (y * y + z * z)), scale.x * s * (x * y + w * z),
             scale.x * s * (x * z - w * y), 0, scale.y * s * (x * y - w * z),
             scale.y * (1 - s * (x * x + z * z)), scale.y * s * (y * z + w * x), 0,
             scale.z * s * (x * z + w * y), scale.z * s * (y * z - w * x),
             scale.z * (1 - s * (x * x + y * y)), 0, position.x, position.y, position.z, 1}};
}
Status Transform::lookAt(Vec3 target, Vec3 up) {
    Vec3 z = position - target;
    Vec3 x = cross(up, z);
    const float zn = std::sqrt(dot(z, z)), xn = std::sqrt(dot(x, x));
    if (!(zn > 1e-7f && xn > 1e-7f && std::isfinite(zn) && std::isfinite(xn)))
        return fail(ErrorCategory::core, ErrorCode::invalidArgument,
                    "Degenerate lookAt direction or up vector");
    x = x * (1 / xn);
    z = z * (1 / zn);
    Vec3 y = cross(z, x);
    rotation = fromBasis(x, y, z);
    return {};
}
Result<Mat4> perspective(Radians fov, float aspect, float nearPlane, float farPlane) {
    if (!(fov.value > 0 && fov.value < std::numbers::pi_v<float> && aspect > 0 && nearPlane > 0 &&
          farPlane > nearPlane && std::isfinite(aspect) && std::isfinite(farPlane)))
        return fail(ErrorCategory::core, ErrorCode::invalidArgument, "Invalid perspective projection");
    double f = 1 / std::tan(double(fov.value) / 2);
    double range = double(nearPlane) - farPlane;
    std::array<double, 4> coefficients{f / aspect, f, (double(farPlane) + nearPlane) / range,
                                       2.0 * farPlane * nearPlane / range};
    for (double value : coefficients)
        if (std::abs(value) > std::numeric_limits<float>::max())
            return fail(ErrorCategory::core, ErrorCode::invalidArgument,
                        "Unrepresentable perspective projection");
    return Mat4{{float(coefficients[0]), 0, 0, 0, 0, float(f), 0, 0, 0, 0, float(coefficients[2]), -1, 0, 0,
                 float(coefficients[3]), 0}};
}
Color fromSRGB(Color c) {
    auto f = [](float v) { return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f); };
    return {f(c.r), f(c.g), f(c.b), c.a};
}
Color toSRGB(Color c) {
    auto f = [](float v) { return v <= 0.0031308f ? 12.92f * v : 1.055f * std::pow(v, 1 / 2.4f) - 0.055f; };
    return {f(c.r), f(c.g), f(c.b), c.a};
}
std::ostream& operator<<(std::ostream& out, Vec2 value) {
    return out << '(' << value.x << ", " << value.y << ')';
}
std::ostream& operator<<(std::ostream& out, Vec3 value) {
    return out << '(' << value.x << ", " << value.y << ", " << value.z << ')';
}
std::ostream& operator<<(std::ostream& out, Vec4 value) {
    return out << '(' << value.x << ", " << value.y << ", " << value.z << ", " << value.w << ')';
}
std::ostream& operator<<(std::ostream& out, Color value) {
    return out << "Color(" << value.r << ", " << value.g << ", " << value.b << ", " << value.a << ')';
}
std::ostream& operator<<(std::ostream& out, AABB value) {
    return out << "AABB{min=" << value.min << ", max=" << value.max << '}';
}
std::ostream& operator<<(std::ostream& out, Ray value) {
    return out << "Ray{origin=" << value.origin << ", direction=" << value.direction << '}';
}
std::ostream& operator<<(std::ostream& out, Radians value) { return out << value.value << " rad"; }
std::ostream& operator<<(std::ostream& out, Degrees value) { return out << value.value << " deg"; }
std::ostream& operator<<(std::ostream& out, Quat value) {
    return out << "Quat(" << value.x << ", " << value.y << ", " << value.z << ", " << value.w << ')';
}
std::ostream& operator<<(std::ostream& out, const Mat3& value) {
    out << '[';
    for (int row = 0; row < 3; ++row) {
        if (row)
            out << ", ";
        out << '[';
        for (int col = 0; col < 3; ++col) {
            if (col)
                out << ", ";
            out << value.data[col * 3 + row];
        }
        out << ']';
    }
    return out << ']';
}
std::ostream& operator<<(std::ostream& out, const Mat4& value) {
    out << '[';
    for (int row = 0; row < 4; ++row) {
        if (row)
            out << ", ";
        out << '[';
        for (int col = 0; col < 4; ++col) {
            if (col)
                out << ", ";
            out << value(row, col);
        }
        out << ']';
    }
    return out << ']';
}
std::ostream& operator<<(std::ostream& out, const Transform& value) {
    return out << "Transform{position=" << value.position << ", rotation=" << value.rotation
               << ", scale=" << value.scale << '}';
}
} // namespace pal
