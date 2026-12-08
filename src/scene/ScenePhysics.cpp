#include "physics/BodyPartition.hpp"
#include "physics/Solver.hpp"
#include "scene/Scene.hpp"
namespace starta {
void Scene::simulate(double dt) {
    std::vector<Entity *> owners;
    std::vector<RigidBody> bodies;
    for (auto &p : objects) {
        auto &e = *p;
        // A script spawned mid-tick must receive onStart before its first contact.
        if (!e.active() || e.hasPendingScript() || (!e.collider && !e.body))
            continue;
        auto b = e.shape();
        if (e.body && b.inverseMass > 0) {
            b.velocity.y -= 9.81 * dt * e.body->gravity;
            auto nextPosition = b.position + b.velocity * dt;
            if (!procedural || physics.collision.resident(nextPosition))
                b.position = nextPosition;
            else
                b.velocity = {};
        }
        if (!e.collider) {
            e.transform.position = b.position;
            e.body->velocity = b.velocity;
            continue;
        }
        owners.push_back(&e);
        bodies.push_back(b);
    }
    Contacts current;
    for (int pass = 0; pass < 4; ++pass) {
        if (procedural)
            for (size_t i = 0; i < bodies.size(); ++i) {
                auto &b = bodies[i];
                if (b.inverseMass && !owners[i]->collider->isTrigger) {
                    if (auto hit = physics.collision.deepest(b)) {
                        Solver::resolve(b, nullptr, *hit);
                        current.emplace(0, owners[i]->id);
                    }
                }
            }
        for (auto [i, j] : BodyPartition::candidates(bodies)) {
            auto &a = bodies[i], &b = bodies[j];
            auto hit = CollisionWorld::pair(a, b);
            if (!hit)
                continue;
            auto &ea = *owners[i], &eb = *owners[j];
            current.emplace(std::min(ea.id, eb.id), std::max(ea.id, eb.id));
            if (!ea.collider->isTrigger && !eb.collider->isTrigger)
                Solver::resolve(a, &b, *hit);
        }
    }
    for (size_t i = 0; i < bodies.size(); ++i) {
        auto &e = *owners[i];
        e.transform.position = bodies[i].position;
        if (e.body) {
            e.body->velocity = bodies[i].velocity;
            e.body->grounded = bodies[i].grounded;
        }
    }
    for (auto [x, y] : current) {
        if (previous.contains({x, y}))
            continue;
        auto a = find(x), b = find(y);
        if (!b || (x && !a))
            continue;
        bool trigger =
            (a && a->collider && a->collider->isTrigger) || (b->collider && b->collider->isTrigger);
        auto notify = [&](Entity *e, Entity *other) {
            if (!e || !e->active())
                return;
            auto sc = e->scripts.size();
            for (size_t k = 0; k < sc; ++k) {
                if (!e->active())
                    break;
                auto &s = *e->scripts[k];
                if (!s.started)
                    continue;
                if (trigger)
                    s.onTriggerEnter(other);
                else
                    s.onCollisionEnter(other);
            }
        };
        notify(a, b);
        notify(b, a);
    }
    previous.swap(current);
}
} // namespace starta
