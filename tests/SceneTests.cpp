#include "mesh/PrimitiveFactory.hpp"
#include "render/DynamicScaler.hpp"
#include "render/Frustum.hpp"
#include "render/GraphicsSettings.hpp"
#include "scene/Animator.hpp"
#include "scene/SceneManager.hpp"
#include <iostream>
using namespace starta;
namespace {
void check(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}
struct Blank final : Scene {
    void build() override {}
};
struct Counts {
    int start = 0, update = 0, fixed = 0, trigger = 0, collision = 0, alive = 0;
};
class Probe final : public Behavior {
    Counts &n;

  public:
    explicit Probe(Counts &c) : n(c) { ++n.alive; }
    ~Probe() { --n.alive; }
    void onStart() override { ++n.start; }
    void onUpdate(double) override { ++n.update; }
    void onFixedUpdate(double) override { ++n.fixed; }
    void onTriggerEnter(Entity *) override { ++n.trigger; }
    void onCollisionEnter(Entity *) override { ++n.collision; }
};
class SpawnDuringTick final : public Behavior {
    Counts &counts;
    bool spawned = false;

  public:
    explicit SpawnDuringTick(Counts &c) : counts(c) {}
    void onFixedUpdate(double) override {
        if (spawned)
            return;
        spawned = true;
        auto &child = scene().spawn("CHILD");
        child.collider.emplace();
        child.attach<Probe>(counts);
    }
};
void lifecycle() {
    Counts c;
    SceneManager manager;
    manager.add("LAB", [] { return std::make_unique<Blank>(); });
    manager.load(0);
    auto &s = manager.scene();
    auto &sensor = s.spawn("SENSOR");
    sensor.collider.emplace();
    sensor.collider->isTrigger = true;
    auto &body = s.spawn("ACTOR");
    body.collider.emplace();
    body.attach<Probe>(c);
    auto &wall = s.spawn("WALL");
    wall.collider.emplace();
    for (int i = 0; i < 8; ++i)
        s.tick(1. / 60, {});
    check(c.start == 1 && c.fixed == 8 && c.update == 8 && c.collision == 1 && c.trigger == 1,
          "Lifecycle counts");
    body.transform.position.x = 5;
    s.tick(1. / 60, {});
    body.transform.position.x = 0;
    s.tick(1. / 60, {});
    check(c.trigger == 2 && c.collision == 2, "Contact re-entry");
    auto id = body.id;
    body.destroy();
    s.tick(1. / 60, {});
    check(!s.find(id) && c.alive == 0, "Deferred destruction");
    s.spawn("OWNER").attach<Probe>(c);
    manager.reset();
    check(!c.alive && manager.scene().entities().empty(), "Reset ownership");
    Counts nested;
    auto &next = manager.scene();
    next.spawn("VOLUME").collider.emplace().isTrigger = true;
    next.spawn("SPAWNER").attach<SpawnDuringTick>(nested);
    next.tick(1. / 60, {});
    next.tick(1. / 60, {});
    check(nested.start == 1 && nested.trigger == 1, "First contact of a newly spawned script");
    manager.reset();
}
void rayTests() {
    Blank s;
    for (auto shape : {Shape::Sphere, Shape::Box, Shape::Capsule}) {
        auto &target = s.spawn("TARGET", {0, 0, -4});
        target.collider = ColliderComponent{shape, {1, 1, 1}, 1, 1};
        auto hit = s.physics.raycast(s, {{}, {0, 0, -4}}, 6);
        check(hit && hit->entity == &target && std::abs(hit->distance - 3) < 1e-8 &&
                  hit->normal.z > .99,
              "Ray surface");
        check(!s.physics.raycast(s, {{}, {0, 0, -1}}, 2), "Ray range");
        check(!s.physics.raycast(s, {{}, {0, 0, -1}}, 10, &target), "Ray ignored entity");
        target.collider->isTrigger = true;
        check(!s.physics.raycast(s, {{}, {0, 0, -1}}, 8, nullptr, false), "Trigger mask");
        if (shape == Shape::Capsule) {
            hit = s.physics.raycast(s, {{0, 3, -4}, {0, -1, 0}}, 8);
            check(hit && std::abs(hit->distance - 1) < 1e-8 && hit->normal.y > .99, "Capsule cap");
        }
        target.destroy();
        s.tick(0, {});
    }
    CameraRig rig;
    rig.mode = CameraMode::TopDown;
    rig.follow({}, .1);
    auto ray = rig.screenToWorldRay(400, 300, 800, 600);
    check(length(cross(ray.direction, rig.camera.position * (-1))) < 1e-8, "Top-down center ray");
    rig.mode = CameraMode::ThirdPerson;
    rig.follow({2, 0, 0}, .1);
    check(dot(rig.camera.forward(), unit(Vec3{2, 0, 0} - rig.camera.position)) > .9999,
          "Follow target");
    check(PrimitiveFactory::createCube() == PrimitiveFactory::createCube() &&
              !PrimitiveFactory::createSphere()->empty() &&
              !PrimitiveFactory::createPlane()->empty() &&
              !PrimitiveFactory::createCylinder()->empty(),
          "Shared primitives");
    // Shared Projection round-trip across aspects and camera orientations.
    Projection proj;
    Camera cam;
    cam.position = {3.5, 2.2, -1.7};
    cam.yaw = .42;
    cam.pitch = -.18;
    for (double aspect : {1.0, 4.0 / 3.0, 16.0 / 10.0, 16.0 / 9.0, 21.0 / 9.0}) {
        for (Vec3 offset : {Vec3{0, 0, -5}, Vec3{1.4, -.8, -4.2}, Vec3{-2.1, 1.3, -6.0}}) {
            Vec3 target = cam.position + cam.forward() * (-offset.z) + cam.right() * offset.x +
                          cross(cam.right(), cam.forward()) * offset.y;
            auto projected = proj.project(cam, target, aspect);
            check(projected.has_value(), "Point in front projects");
            auto back = proj.ray(cam, projected->x, projected->y, aspect);
            Vec3 delta = target - back.origin;
            double along = dot(delta, back.direction);
            check(along > 0 && length(delta - back.direction * along) < 1e-9,
                  "Projection round-trip");
        }
        check(!proj.project(cam, cam.position - cam.forward() * 2, aspect).has_value(),
              "Point behind camera rejected");
    }
    // FrameSize and GraphicsSettings scaling.
    check(FrameSize::make({0, 0}, {0, 0}, 1.f).empty(), "Empty FrameSize");
    auto retina = FrameSize::make({640, 400}, {1280, 800}, .75f);
    check(retina.scene == PixelSize{960, 600} && std::abs(retina.contentScale - 2.0) < 1e-9 &&
              std::abs(retina.aspect - 1.6) < 1e-9,
          "Retina FrameSize");
    auto tiny = FrameSize::make({2, 2}, {2, 2}, .5f);
    check(tiny.scene == PixelSize{1, 1}, "Minimum scene pixel size");
    GraphicsSettings gs;
    check(gs.resolvedScale(1.0) == 1.f && gs.resolvedScale(2.0) == .75f, "Automatic scale");
    gs.renderScale = .82f;
    check(gs.resolvedScale(1.0) == .85f, "Nearest scale snap");
    gs.renderScale = .4f;
    check(gs.resolvedScale(1.0) == .5f, "Lowest scale snap");
    // Picking with FrameSize stays invariant under render scale and content scale.
    auto r1 = rig.screenToWorldRay(320, 200, FrameSize::make({640, 400}, {640, 400}, 1.f));
    auto r2 = rig.screenToWorldRay(320, 200, FrameSize::make({640, 400}, {1280, 800}, .75f));
    check(length(r1.direction - r2.direction) < 1e-12, "Picking invariant to scale");

    // Milestone B: FixedClock alpha and physics transform interpolation.
    FixedClock clk;
    int ticks = 0;
    clk.advance(FixedClock::step * 1.5, [&](double) { ++ticks; });
    check(ticks == 1 && std::abs(clk.alpha() - .5) < 1e-9, "FixedClock alpha");
    Blank interpScene;
    auto &mover = interpScene.spawn("Mover", {0, 10, 0});
    mover.body = RigidBodyComponent{{6, 0, 0}, 1.f, 0.f}; // Constant +X velocity, zero gravity.
    auto &nonPhys = interpScene.spawn("StaticAnim", {0, 0, 0});
    interpScene.tick(FixedClock::step * 1.5, {});
    check(mover.transform.hasPrevious && !nonPhys.transform.hasPrevious,
          "Only physics bodies snapshot previous transform");
    auto mid = mover.transform.interpolated(interpScene.interpolationAlpha());
    check(mid.position.x > mover.transform.previousPosition.x &&
              mid.position.x < mover.transform.position.x,
          "Interpolated position between ticks");

    // Milestone C & D: Material presets and spotlight cone cosines.
    auto stone = MaterialAsset::stone();
    auto metal = MaterialAsset::metal();
    auto water = MaterialAsset::water();
    check(stone->texture == ProceduralTexture::Stone && stone->triplanar &&
              metal->metallic > .9f && water->planarReflection,
          "Material presets");
    auto spot = PointLightComponent::spot({1, 1, 1}, 2.f, 10.f, {0, -1, 0}, 20., 35.);
    check(spot.isSpot() && spot.innerConeCos > spot.outerConeCos, "Spotlight cone");

    // Milestone E: DynamicScaler hysteresis and cooldown.
    DynamicScaler scaler;
    scaler.cooldownFrames = 5;
    scaler.reset(1.f);
    for (int i = 0; i < 60; ++i)
        scaler.update(14.0, 10.f);
    check(scaler.currentScale() < 1.f, "DynamicScaler steps down under GPU load");
    float held = scaler.currentScale();
    for (int i = 0; i < 30; ++i)
        scaler.update(9.5, 10.f); // Inside deadband: must stay stable.
    check(scaler.currentScale() == held, "DynamicScaler deadband stability");
    for (int i = 0; i < 120; ++i)
        scaler.update(3.5, 10.f);
    check(scaler.currentScale() == 1.f, "DynamicScaler recovers to 100%");

    // Milestone 1 (v0.3): 6-plane Frustum culling.
    Camera fcam;
    fcam.position = {};
    fcam.yaw = fcam.pitch = 0; // Looks along -Z, right is +X.
    Frustum fr = Frustum::fromCamera(fcam.forward(), fcam.right(), 16. / 9., Projection{});
    check(fr.containsSphere({0, 0, -6}, .5), "Sphere ahead inside frustum");
    check(!fr.containsSphere({0, 0, 6}, .5), "Sphere behind culled");
    check(!fr.containsSphere({30, 0, -6}, .5), "Sphere far right culled");
    check(!fr.containsSphere({0, 30, -6}, .5), "Sphere far top culled");
    check(!fr.containsSphere({0, 0, -2500}, 1.), "Sphere past far plane culled");
    check(fr.containsBox({-1, -1, -8}, {1, 1, -4}), "AABB ahead inside frustum");
    check(!fr.containsBox({-1, -1, 4}, {1, 1, 8}), "AABB behind culled");

    // O(1) Scene::find() + compaction across 2,000 entities.
    Blank bulk;
    std::vector<std::uint64_t> ids;
    ids.reserve(2000);
    for (int i = 0; i < 2000; ++i)
        ids.push_back(bulk.spawn("E" + std::to_string(i), {double(i), 0, 0}).id);
    for (size_t i = 0; i < ids.size(); i += 2)
        bulk.find(ids[i])->destroy();
    bulk.tick(0, {});
    check(bulk.entities().size() == 1000, "Compacted 1000 surviving entities");
    for (size_t i = 0; i < ids.size(); ++i)
        check((bulk.find(ids[i]) != nullptr) == ((i % 2) == 1), "O(1) find after compaction");

    // Parent-child hierarchy, dirty-flag caching, cycle rejection, and cascade destroy.
    Blank hier;
    auto &root = hier.spawn("Root", {10, 0, 0});
    root.transform.rotation.y = -pi / 2; // +X local maps to -Z world (right() = (0, 0, -1)).
    auto &arm = hier.spawn("Arm", {2, 0, 0});
    arm.setParent(root.id);
    auto &hand = hier.spawn("Hand", {3, 1, 0});
    hand.setParent(arm.id);
    auto &detached = hier.spawn("Survivor", {0, 0, 0});
    detached.setParent(root.id);
    detached.clearParent();

    auto handW1 = hier.worldTransform(hand);
    check(length(handW1.position - Vec3{10, 1, -5}) < 1e-9, "3-level hierarchy world position");
    auto verBefore = hand.worldVersion();
    auto handW2 = hier.worldTransform(hand);
    check(hand.worldVersion() == verBefore && handW2.position == handW1.position,
          "Static hierarchy does not recompute");
    root.transform.position.y = 4;
    auto handW3 = hier.worldTransform(hand);
    check(hand.worldVersion() > verBefore && std::abs(handW3.position.y - 5.) < 1e-9,
          "Parent movement propagates to descendants");

    bool rejectedCycle = false;
    try {
        root.setParent(hand.id);
    } catch (const std::invalid_argument &) {
        rejectedCycle = true;
    }
    check(rejectedCycle, "Cyclic parenting rejected");

    // Cascade destroy destroys children, while detached child survives.
    auto armId = arm.id, handId = hand.id, survId = detached.id;
    root.destroy();
    check(!hier.find(armId) && !hier.find(handId) && hier.find(survId) != nullptr,
          "Cascade destroy marks descendants inactive");
    hier.tick(0, {});
    check(hier.entities().size() == 1 && hier.find(survId) != nullptr,
          "Cascade destroy compacts subtree");

    // Multi-behavior entity + Animator keyframe & procedural sway/spin.
    Blank animScene;
    Counts multiCounts;
    auto &bot = animScene.spawn("Bot", {0, 0, 0});
    bot.attach<Probe>(multiCounts);
    auto &anim = bot.attach<Animator>();
    anim.spin({0, 2.0, 0}).bob({0, 1.0, 0}, pi);
    check(bot.behaviorCount() == 2 && bot.getBehavior<Animator>() == &anim,
          "Multiple behaviors attached and queryable");
    for (int i = 0; i < 5; ++i)
        animScene.tick(.1, {});
    check(multiCounts.start == 1 && multiCounts.update == 5 &&
              std::abs(bot.transform.rotation.y - 1.0) < 1e-9 &&
              std::abs(bot.transform.position.y - 1.0) < 1e-9,
          "Animator procedural spin and bob");
    KeyframeTrack track;
    track.ease = Ease::Linear;
    track.mode = Playback::PingPong;
    track.keys = {{0., {0, 0, 0}}, {1., {10, 0, 0}}};
    check(std::abs(track.evaluate(.5).x - 5.) < 1e-9 &&
              std::abs(track.evaluate(1.5).x - 5.) < 1e-9,
          "KeyframeTrack linear ping-pong");
}
void streamedScene() {
    SceneManager manager;
    manager.add("STREAM", [] { return std::make_unique<Blank>(); });
    manager.load(0);
    for (int i = 0; i < 3; ++i) {
        auto &scene = manager.scene();
        scene.enableWorld({}, 1, 1);
        auto hit = scene.physics.raycast(scene, {{0, 60, 0}, {0, -1, 0}}, 100);
        check(hit && !hit->entity, "Streamed terrain ray");
        scene.tick(1. / 60, {});
        manager.reset();
        check(manager.scene().terrain.residents().empty(), "Stream cleanup on reset");
    }
}
} // namespace
int main() {
    try {
        lifecycle();
        rayTests();
        streamedScene();
        std::cout << "PASS scene lifecycle, contacts, camera, raycasts and stream disposal\n";
    } catch (const std::exception &e) {
        std::cerr << "FAIL " << e.what() << '\n';
        return 1;
    }
}
