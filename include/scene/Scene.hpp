#pragma once
#include "core/FixedClock.hpp"
#include "game/GameInput.hpp"
#include "game/HudCanvas.hpp"
#include "physics/PhysicsEngine.hpp"
#include "render/CameraRig.hpp"
#include "scene/Entity.hpp"
#include "scene/SceneLighting.hpp"
#include "scene/ProceduralWorld.hpp"
#include <set>
namespace starta {
/// Owns entities, contact history, fixed clock and optional streamed terrain.
class Scene {
    using Pair = std::pair<std::uint64_t, std::uint64_t>;
    using Contacts = std::set<Pair>;
    std::vector<std::unique_ptr<Entity>> objects;
    Contacts previous;
    std::uint64_t next = 1;
    FixedClock clock;
    void startScripts();
    void fixed(double);
    void simulate(double);

  protected:
    virtual void onUpdate(double) {}

  public:
    virtual ~Scene();
    virtual void build() = 0;
    virtual void drawHud(HudCanvas &) const {}
    WorldState terrain;
    PhysicsEngine physics{terrain};
    std::unique_ptr<ProceduralWorld> procedural;
    SceneLighting lighting;
    CameraRig rig;
    std::uint64_t cameraTarget = 0;
    bool interpolateTransforms = true;
    GameInput input;
    double interpolationAlpha() const { return clock.alpha(); }
    Entity &spawn(std::string name, Vec3 position = {});
    Entity *find(std::uint64_t) const;
    const auto &entities() const { return objects; }
    void enableWorld(Seeds seeds = {}, int radius = 3, int budget = 2);
    void tick(double dt, const GameInput &);
};
} // namespace starta
