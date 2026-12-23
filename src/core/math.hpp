#pragma once
// Small, dependency free 3D math helpers.
//
// Coordinate convention used throughout the game code (kept from the
// original data so that numbers from the level files can be used verbatim):
//   +X = right, +Y = DOWN, +Z = forward. One unit = one original world unit.
//   Angles in radians unless a function name says otherwise. The original
//   files store angles in "PSX units" where 4096 = one full turn.

#include <algorithm>
#include <cmath>

namespace rcsc {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 2.0f * kPi;

inline float psxAngleToRadians(float psxUnits) { return psxUnits * (kTwoPi / 4096.0f); }
inline float radiansToPsxAngle(float radians) { return radians * (4096.0f / kTwoPi); }

/// Converts a 16.16 fixed point integer into a float.
inline float fixed16ToFloat(int value) { return static_cast<float>(value) / 65536.0f; }

struct Vec2 {
    float x = 0, y = 0;
};

struct Vec3 {
    float x = 0, y = 0, z = 0;

    constexpr Vec3() = default;
    constexpr Vec3(float xValue, float yValue, float zValue) : x(xValue), y(yValue), z(zValue) {}

    Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator-() const { return {-x, -y, -z}; }
    Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
    Vec3 operator/(float s) const { return {x / s, y / s, z / s}; }
    Vec3& operator+=(const Vec3& o) { x += o.x; y += o.y; z += o.z; return *this; }
    Vec3& operator-=(const Vec3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
    Vec3& operator*=(float s) { x *= s; y *= s; z *= s; return *this; }
    float& operator[](int i) { return i == 0 ? x : (i == 1 ? y : z); }
    float operator[](int i) const { return i == 0 ? x : (i == 1 ? y : z); }
};

inline Vec3 operator*(float s, const Vec3& v) { return v * s; }
inline float dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(const Vec3& a, const Vec3& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float length(const Vec3& v) { return std::sqrt(dot(v, v)); }
inline float lengthXZ(const Vec3& v) { return std::sqrt(v.x * v.x + v.z * v.z); }
inline Vec3 normalize(const Vec3& v) {
    float len = length(v);
    return len > 1e-12f ? v / len : Vec3{0, 0, 0};
}
inline Vec3 lerp(const Vec3& a, const Vec3& b, float t) { return a + (b - a) * t; }

/// Wraps an angle into the range [-pi, pi).
inline float wrapAngle(float a) {
    a = std::fmod(a + kPi, kTwoPi);
    if (a < 0) a += kTwoPi;
    return a - kPi;
}

/// 3x3 rotation matrix, row major. Columns are the local axes in world space.
struct Mat3 {
    float m[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};

    static Mat3 identity() { return {}; }
    static Mat3 rotationX(float a);
    static Mat3 rotationY(float a);
    static Mat3 rotationZ(float a);
    /// Rotation built from Euler angles as stored in the level files.
    /// Applied in the order X, then Y, then Z (R = Rz * Ry * Rx is NOT used;
    /// see implementation for the exact convention).
    static Mat3 fromEulerXYZ(const Vec3& angles);
    /// Rotation of angle `a` (radians) around a unit axis.
    static Mat3 axisAngle(const Vec3& axis, float a);

    Vec3 operator*(const Vec3& v) const {
        return {m[0][0] * v.x + m[0][1] * v.y + m[0][2] * v.z,
                m[1][0] * v.x + m[1][1] * v.y + m[1][2] * v.z,
                m[2][0] * v.x + m[2][1] * v.y + m[2][2] * v.z};
    }
    Mat3 operator*(const Mat3& o) const;
    Mat3 transposed() const;
    Vec3 column(int c) const { return {m[0][c], m[1][c], m[2][c]}; }
    /// Re-orthonormalizes the matrix (counteracts numeric drift).
    void orthonormalize();
};

/// 4x4 matrix, column major (OpenGL layout): element (row r, col c) = m[c*4+r].
struct Mat4 {
    float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

    static Mat4 identity() { return {}; }
    static Mat4 translation(const Vec3& t);
    static Mat4 scale(const Vec3& s);
    static Mat4 fromRotation(const Mat3& r);
    static Mat4 perspective(float fovYRadians, float aspect, float zNear, float zFar);
    static Mat4 orthographic(float left, float right, float bottom, float top, float zNear, float zFar);
    /// View matrix looking from `eye` to `target`. `up` is given in world space.
    static Mat4 lookAt(const Vec3& eye, const Vec3& target, const Vec3& up);

    Mat4 operator*(const Mat4& o) const;
    Vec3 transformPoint(const Vec3& p) const;
    float& at(int row, int col) { return m[col * 4 + row]; }
    float at(int row, int col) const { return m[col * 4 + row]; }
};

/// Model matrix for a placed object: translation * rotation * scale.
inline Mat4 objectTransform(const Vec3& position, const Mat3& rotation, const Vec3& scale) {
    return Mat4::translation(position) * Mat4::fromRotation(rotation) * Mat4::scale(scale);
}

inline float clampf(float v, float lo, float hi) { return std::clamp(v, lo, hi); }

/// Exponential smoothing factor for a per-tick damping constant that was
/// defined for `referenceHz` and is now applied at `tickHz`.
inline float rescaleDamping(float perTickFactor, float referenceHz, float tickHz) {
    return std::pow(perTickFactor, referenceHz / tickHz);
}

} // namespace rcsc
