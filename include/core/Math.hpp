#pragma once
#include <algorithm>
#include <cmath>
#include <numbers>

namespace starta {
struct Vec3 {
    double x{}, y{}, z{};
    Vec3 operator+(Vec3 b) const {
        return {x + b.x, y + b.y, z + b.z};
    }
    Vec3 operator-(Vec3 b) const {
        return {x - b.x, y - b.y, z - b.z};
    }
    Vec3 operator*(double s) const {
        return {x * s, y * s, z * s};
    }
    Vec3 &operator+=(Vec3 b) {
        return *this = *this + b;
    }
    bool operator==(const Vec3 &) const = default;
};
inline double dot(Vec3 a, Vec3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
inline Vec3 cross(Vec3 a, Vec3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline double length(Vec3 a) {
    return std::sqrt(dot(a, a));
}
inline Vec3 unit(Vec3 v, Vec3 fallback = {0, 1, 0}) {
    double n = length(v);
    return n > 1e-10 ? v * (1 / n) : fallback;
}
inline double smooth(double lo, double hi, double v) {
    double t = std::clamp((v - lo) / (hi - lo), 0., 1.);
    return t * t * (3 - 2 * t);
}
constexpr double pi = std::numbers::pi_v<double>;
struct Box {
    Vec3 center, half;
    bool operator==(const Box &) const = default;
};
} // namespace starta
