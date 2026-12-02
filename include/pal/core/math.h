#pragma once
#include <array>
#include <cmath>
#include <iosfwd>
#include <numbers>
#include <pal/core/core.h>

namespace pal {
struct Vec2 {
    float x{}, y{};
};
struct Vec3 {
    float x{}, y{}, z{};
};
struct Vec4 {
    float x{}, y{}, z{}, w{};
};
struct Color {
    float r{}, g{}, b{}, a{1};
};
struct AABB {
    Vec3 min{}, max{};
};
struct Ray {
    Vec3 origin{}, direction{0, 0, -1};
};
struct Radians {
    float value;
};
struct Degrees {
    float value;
};
constexpr Radians radians(Degrees d) { return {d.value * std::numbers::pi_v<float> / 180}; }
constexpr Degrees degrees(Radians r) { return {r.value * 180 / std::numbers::pi_v<float>}; }
constexpr Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
constexpr Vec3& operator+=(Vec3& a, Vec3 b) { 
    a.x += b.x; 
    a.y += b.y; 
    a.z += b.z; 
    return a; 
}
constexpr Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
constexpr Vec3& operator-=(Vec3& a, Vec3 b) { 
    a.x -= b.x; 
    a.y -= b.y; 
    a.z -= b.z; 
    return a; 
}
constexpr Vec3 operator*(Vec3 v, float k) { return {v.x * k, v.y * k, v.z * k}; }
constexpr Vec3& operator*=(Vec3& a, Vec3 b) { 
    a.x *= b.x; 
    a.y *= b.y; 
    a.z *= b.z; 
    return a; 
}
constexpr Vec3& operator*=(Vec3& a, float b) { 
    a.x *= b; 
    a.y *= b; 
    a.z *= b; 
    return a; 
}
constexpr float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
constexpr Vec3 cross(Vec3 a, Vec3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
struct Quat {
    float x{}, y{}, z{}, w{1};
};
struct Mat3 {
    std::array<float, 9> data{1, 0, 0, 0, 1, 0, 0, 0, 1};
};
/// Column-major matrix acting on column vectors.
struct Mat4 {
    std::array<float, 16> data{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    float& operator()(int row, int col) { return data[col * 4 + row]; }
    float operator()(int row, int col) const { return data[col * 4 + row]; }
};
PAL_API Mat4 operator*(const Mat4& a, const Mat4& b);
PAL_API Vec3 transformPoint(const Mat4& m, Vec3 p);
/// Invert an affine transform. Singular transforms return an error.
PAL_API Result<Mat4> inverseAffine(const Mat4& m);
PAL_API Result<Mat4> perspective(Radians verticalFov, float aspect, float nearPlane, float farPlane);
PAL_API Color fromSRGB(Color srgb);
PAL_API Color toSRGB(Color linear);

struct PAL_API Transform {
    Vec3 position{};
    Quat rotation{};
    Vec3 scale{1, 1, 1};
    Mat4 matrix() const;
    /// Decompose a nonsingular affine TRS, rejecting shear.
    static Result<Transform> fromMatrix(const Mat4& m);
    /// Orient local -Z toward a target in parent coordinates.
    Status lookAt(Vec3 target, Vec3 up = {0, 1, 0});
};
PAL_API std::ostream& operator<<(std::ostream& out, Vec2 value);
PAL_API std::ostream& operator<<(std::ostream& out, Vec3 value);
PAL_API std::ostream& operator<<(std::ostream& out, Vec4 value);
PAL_API std::ostream& operator<<(std::ostream& out, Color value);
PAL_API std::ostream& operator<<(std::ostream& out, AABB value);
PAL_API std::ostream& operator<<(std::ostream& out, Ray value);
PAL_API std::ostream& operator<<(std::ostream& out, Radians value);
PAL_API std::ostream& operator<<(std::ostream& out, Degrees value);
PAL_API std::ostream& operator<<(std::ostream& out, Quat value);
PAL_API std::ostream& operator<<(std::ostream& out, const Mat3& value);
PAL_API std::ostream& operator<<(std::ostream& out, const Mat4& value);
PAL_API std::ostream& operator<<(std::ostream& out, const Transform& value);
} // namespace pal
