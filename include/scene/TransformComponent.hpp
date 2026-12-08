#pragma once
#include "core/Math.hpp"
namespace starta {
/// Euler angles in radians: pitch about X, heading about Y, roll about local Z.
struct TransformComponent {
    Vec3 position{}, rotation{}, scale{1, 1, 1};
    Vec3 forward() const;
    Vec3 right() const;
};
} // namespace starta
