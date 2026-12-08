#include "physics/RigidBody.hpp"
namespace starta {
RigidBody RigidBody::player(Vec3 p) {
    RigidBody b;
    b.shape = Shape::Capsule;
    b.position = p;
    b.radius = .38;
    b.segment = .52;
    b.inverseMass = 1. / 75;
    b.restitution = 0;
    return b;
}
Vec3 RigidBody::extent() const {
    return shape == Shape::Box ? half : Vec3{radius, radius + segment, radius};
}
} // namespace starta
