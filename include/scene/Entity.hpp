#pragma once
#include "scene/Behavior.hpp"
#include "scene/ColliderComponent.hpp"
#include "scene/MeshComponent.hpp"
#include "scene/PointLightComponent.hpp"
#include "scene/ReflectionProbeComponent.hpp"
#include "scene/RigidBodyComponent.hpp"
#include "scene/TransformComponent.hpp"
#include <optional>
#include <string>
namespace starta {
/// Stable address until the end of its destruction frame. Persist IDs across frames.
class Entity {
    friend class Scene;
    Scene &parent;
    bool alive = true;
    std::unique_ptr<Behavior> script;
    Entity(Scene &s, std::uint64_t id, std::string name)
        : parent(s), id(id), name(std::move(name)) {}

  public:
    const std::uint64_t id;
    std::string name;
    TransformComponent transform;
    std::optional<PointLightComponent> pointLight;
    std::optional<ReflectionProbeComponent> reflectionProbe;
    std::optional<MeshComponent> mesh;
    std::optional<RigidBodyComponent> body;
    std::optional<ColliderComponent> collider;
    Scene &scene() const { return parent; }
    void destroy() { alive = false; }
    bool active() const { return alive; }
    template <class T, class... Args> T &attach(Args &&...args) {
        if (script)
            throw std::logic_error("Entity already has a behavior");
        auto p = std::make_unique<T>(std::forward<Args>(args)...);
        auto &result = *p;
        p->owner = this;
        script = std::move(p);
        return result;
    }
    RigidBody shape() const;
};
} // namespace starta
