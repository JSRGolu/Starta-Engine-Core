#pragma once
#include "physics/RigidBody.hpp"
namespace starta {
/// Upright world-space box half extents, sphere radius or capsule half-segment and radius.
struct ColliderComponent {
    Shape shape = Shape::Box;
    Vec3 half{.5, .5, .5};
    double radius = .5, segment = 0;
    bool isTrigger = false;
};
} // namespace starta
