#pragma once
#include "core/Math.hpp"
namespace starta {
enum class Shape { Sphere, Capsule, Box };
/// Upright translational bodies. A capsule's segment is its half-length excluding end caps.
struct RigidBody {
    Shape shape = Shape::Sphere;
    Vec3 position{}, velocity{}, acceleration{}, half{.55, .55, .55};
    double radius = .55, segment = 0, inverseMass = 1, restitution = .18, friction = .65,
           damping = .12;
    bool grounded = false;
    static RigidBody player(Vec3 position);
    Vec3 extent() const;
};
struct Contact {
    Vec3 normal;
    double depth;
};
} // namespace starta
