#include "scene/Entity.hpp"
namespace starta {
Scene &Behavior::scene() const { return entity().scene(); }
RigidBody Entity::shape() const {
    RigidBody b;
    b.position = transform.position;
    b.inverseMass = 0;
    if (collider) {
        b.shape = collider->shape;
        b.radius = collider->radius;
        b.segment = collider->segment;
        b.half = collider->half;
    }
    if (body) {
        b.velocity = body->velocity;
        b.inverseMass = body->inverseMass;
        b.friction = body->friction;
        b.restitution = body->restitution;
    }
    return b;
}
} // namespace starta
