#pragma once

#include <cmath>
#include <array>

namespace xyzedit {

struct Vec3 {
    double x = 0, y = 0, z = 0;

    Vec3() = default;
    Vec3(double x, double y, double z) : x(x), y(y), z(z) {}

    Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator*(double s) const { return {x * s, y * s, z * s}; }
    Vec3 operator/(double s) const { return {x / s, y / s, z / s}; }
    Vec3& operator+=(const Vec3& o) { x += o.x; y += o.y; z += o.z; return *this; }
    Vec3& operator-=(const Vec3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }

    double dot(const Vec3& o) const { return x * o.x + y * o.y + z * o.z; }
    Vec3 cross(const Vec3& o) const {
        return {y * o.z - z * o.y, z * o.x - x * o.z, x * o.y - y * o.x};
    }
    double length() const { return std::sqrt(x * x + y * y + z * z); }
    double length_sq() const { return x * x + y * y + z * z; }
    Vec3 normalized() const {
        double l = length();
        return l > 1e-12 ? *this / l : Vec3{0, 0, 0};
    }
};

inline double distance(const Vec3& a, const Vec3& b) { return (a - b).length(); }

// 3x3 rotation matrix (column-major storage)
struct Mat3 {
    std::array<double, 9> m = {1, 0, 0, 0, 1, 0, 0, 0, 1};  // identity

    double& operator()(int r, int c) { return m[c * 3 + r]; }
    double operator()(int r, int c) const { return m[c * 3 + r]; }

    Vec3 operator*(const Vec3& v) const {
        return {m[0] * v.x + m[3] * v.y + m[6] * v.z,
                m[1] * v.x + m[4] * v.y + m[7] * v.z,
                m[2] * v.x + m[5] * v.y + m[8] * v.z};
    }

    Mat3 operator*(const Mat3& o) const {
        Mat3 r;
        for (int c = 0; c < 3; ++c)
            for (int row = 0; row < 3; ++row) {
                r(row, c) = 0;
                for (int k = 0; k < 3; ++k) r(row, c) += (*this)(row, k) * o(k, c);
            }
        return r;
    }

    static Mat3 identity() { return {}; }

    static Mat3 rotation_x(double rad) {
        Mat3 r;
        double c = std::cos(rad), s = std::sin(rad);
        r(1, 1) = c;  r(1, 2) = -s;
        r(2, 1) = s;  r(2, 2) = c;
        return r;
    }

    static Mat3 rotation_y(double rad) {
        Mat3 r;
        double c = std::cos(rad), s = std::sin(rad);
        r(0, 0) = c;  r(0, 2) = s;
        r(2, 0) = -s; r(2, 2) = c;
        return r;
    }

    static Mat3 rotation_z(double rad) {
        Mat3 r;
        double c = std::cos(rad), s = std::sin(rad);
        r(0, 0) = c;  r(0, 1) = -s;
        r(1, 0) = s;  r(1, 1) = c;
        return r;
    }

    // Rotation around arbitrary axis (Rodrigues)
    static Mat3 rotation_axis(const Vec3& axis, double rad) {
        Vec3 u = axis.normalized();
        double c = std::cos(rad), s = std::sin(rad), t = 1.0 - c;
        Mat3 r;
        r(0, 0) = t * u.x * u.x + c;
        r(0, 1) = t * u.x * u.y - s * u.z;
        r(0, 2) = t * u.x * u.z + s * u.y;
        r(1, 0) = t * u.x * u.y + s * u.z;
        r(1, 1) = t * u.y * u.y + c;
        r(1, 2) = t * u.y * u.z - s * u.x;
        r(2, 0) = t * u.x * u.z - s * u.y;
        r(2, 1) = t * u.y * u.z + s * u.x;
        r(2, 2) = t * u.z * u.z + c;
        return r;
    }
};

// Orthographic projection: just drop Z, scale by zoom, offset to screen center
struct Projection {
    double zoom = 40.0;    // pixels per Angstrom
    double cx = 0, cy = 0; // screen center

    void screen_pos(const Vec3& world, double& sx, double& sy) const {
        sx = cx + world.x * zoom;
        sy = cy - world.y * zoom;  // Y flipped for screen coords
    }
};

}  // namespace xyzedit
