#pragma once
#include "core/Math.hpp"
namespace starta {
/// Euler angles in radians: pitch about X, heading about Y, roll about local Z.
struct TransformComponent {
    Vec3 position{}, rotation{}, scale{1, 1, 1};
    // Previous fixed-step state used for smooth rendering between 60 Hz simulation ticks.
    Vec3 previousPosition{}, previousRotation{};
    bool hasPrevious = false;
    void snapshot() {
        previousPosition = position;
        previousRotation = rotation;
        hasPrevious = true;
    }
    TransformComponent interpolated(double alpha) const {
        if (!hasPrevious)
            return *this;
        double t = std::clamp(alpha, 0., 1.);
        TransformComponent out = *this;
        out.position = previousPosition + (position - previousPosition) * t;
        out.rotation = {
            previousRotation.x + std::remainder(rotation.x - previousRotation.x, 2 * pi) * t,
            previousRotation.y + std::remainder(rotation.y - previousRotation.y, 2 * pi) * t,
            previousRotation.z + std::remainder(rotation.z - previousRotation.z, 2 * pi) * t,
        };
        return out;
    }
    Vec3 forward() const;
    Vec3 right() const;
};
} // namespace starta
