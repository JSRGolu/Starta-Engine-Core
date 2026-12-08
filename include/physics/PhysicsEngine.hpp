#pragma once
#include "core/ObjectPool.hpp"
#include "physics/CollisionWorld.hpp"
#include "physics/Ray.hpp"
namespace starta {
class Scene;
class PhysicsEngine {
    ObjectPool<RigidBody> slots{129};
    std::vector<Subscription> connections;

  public:
    CollisionWorld collision;
    explicit PhysicsEngine(WorldState &);
    auto bodies() { return slots.live(); }
    auto bodies() const { return slots.live(); }
    void reset(RigidBody player);
    bool spawn(RigidBody);
    void update(double dt);
    std::optional<RayHit> raycast(const Scene &, Ray, double maxDistance,
                                  const Entity *ignore = nullptr, bool triggers = true) const;
    void fixedUpdate(double dt);
};
} // namespace starta
