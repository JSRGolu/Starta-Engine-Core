#include "assets/AssetCache.hpp"
#include "assets/ModelLoader.hpp"
#include "assets/TextureLoader.hpp"
#include "game/SettingsCodec.hpp"
#include "game/SettingsMenu.hpp"
#include "game/UiContext.hpp"
#include "input/InputMap.hpp"
#include "mesh/PrimitiveFactory.hpp"
#include "render/DynamicScaler.hpp"
#include "render/Frustum.hpp"
#include "render/GraphicsSettings.hpp"
#include "scene/AnimationPlayer.hpp"
#include "scene/Animator.hpp"
#include "scene/SceneManager.hpp"
#include "scene/TimeOfDay.hpp"
#include <cstring>
#include <fstream>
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

// Helper: builds a minimal valid 2x2 uncompressed 32-bit TGA (top-left origin) in memory.
std::vector<std::uint8_t> makeTestTga2x2(std::array<std::array<std::uint8_t, 4>, 4> rgba) {
    std::vector<std::uint8_t> out(18 + 16, 0);
    out[2] = 2;    // Uncompressed true-color
    out[12] = 2;   // width = 2
    out[14] = 2;   // height = 2
    out[16] = 32;  // 32 bpp
    out[17] = 0x28; // top-left origin + 8 alpha bits
    for (size_t i = 0; i < 4; ++i) {
        // TGA stores BGRA
        out[18 + i * 4 + 0] = rgba[i][2];
        out[18 + i * 4 + 1] = rgba[i][1];
        out[18 + i * 4 + 2] = rgba[i][0];
        out[18 + i * 4 + 3] = rgba[i][3];
    }
    return out;
}

std::vector<std::uint8_t> buildTestSkinnedGlb() {
    std::vector<std::uint8_t> bin;
    auto appendAligned = [&](const void *src, size_t n) -> std::pair<size_t, size_t> {
        while (bin.size() % 4 != 0)
            bin.push_back(0);
        size_t off = bin.size();
        bin.resize(off + n);
        std::memcpy(bin.data() + off, src, n);
        return {off, n};
    };
    // 2 triangles forming a thin vertical strip from y=0..2: bottom verts (bone 0), top verts (bone 1)
    float pos[] = {
        -.2f, 0.f, 0.f, .2f, 0.f, 0.f, .2f, 2.f, 0.f, -.2f, 2.f, 0.f,
    };
    float nrm[] = {0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1};
    float uv[] = {0, 1, 1, 1, 1, 0, 0, 0}; // glTF V=0 top, V=1 bottom
    std::uint8_t joints[] = {
        0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0,
    };
    float weights[] = {
        1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0,
    };
    std::uint16_t idx[] = {0, 1, 2, 0, 2, 3};
    // Inverse bind matrices: bone 0 at origin, bone 1 at (0, 1, 0) -> IBM translates by (0, -1, 0)
    float ibms[32] = {
        1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1,
        1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, -1, 0, 1,
    };
    // Animation clip 0 ("Idle"): identity rot on node 2 (TipBone)
    // Animation clip 1 ("Bend90"): 90 deg around +Z on node 2 (TipBone)
    float times[] = {0.f, 1.f};
    float rotIdle[] = {0, 0, 0, 1, 0, 0, 0, 1};
    float s45 = std::sin(float(pi) / 4.f), c45 = std::cos(float(pi) / 4.f);
    float rotBend[] = {0, 0, s45, c45, 0, 0, s45, c45};

    // Embedded 2x2 TGA image (green-roughness=128, blue-metallic=204 for MR test too)
    auto tga = makeTestTga2x2({{{{255, 128, 204, 255}}, {{255, 128, 204, 255}},
                                {{255, 128, 204, 255}}, {{255, 128, 204, 255}}}});

    auto bvPos = appendAligned(pos, sizeof(pos));
    auto bvNrm = appendAligned(nrm, sizeof(nrm));
    auto bvUv = appendAligned(uv, sizeof(uv));
    auto bvJnt = appendAligned(joints, sizeof(joints));
    auto bvWgt = appendAligned(weights, sizeof(weights));
    auto bvIdx = appendAligned(idx, sizeof(idx));
    auto bvIbm = appendAligned(ibms, sizeof(ibms));
    auto bvTim = appendAligned(times, sizeof(times));
    auto bvIdl = appendAligned(rotIdle, sizeof(rotIdle));
    auto bvBnd = appendAligned(rotBend, sizeof(rotBend));
    auto bvImg = appendAligned(tga.data(), tga.size());
    while (bin.size() % 4 != 0)
        bin.push_back(0);

    std::string json = "{";
    json += "\"asset\":{\"version\":\"2.0\"},";
    json += "\"buffers\":[{\"byteLength\":" + std::to_string(bin.size()) + "}],";
    json += "\"bufferViews\":[";
    auto addBv = [&](std::pair<size_t, size_t> p, bool comma = true) {
        json += "{\"buffer\":0,\"byteOffset\":" + std::to_string(p.first) +
                ",\"byteLength\":" + std::to_string(p.second) + "}";
        if (comma)
            json += ",";
    };
    addBv(bvPos);
    addBv(bvNrm);
    addBv(bvUv);
    addBv(bvJnt);
    addBv(bvWgt);
    addBv(bvIdx);
    addBv(bvIbm);
    addBv(bvTim);
    addBv(bvIdl);
    addBv(bvBnd);
    addBv(bvImg, false);
    json += "],\"accessors\":[";
    json += "{\"bufferView\":0,\"componentType\":5126,\"count\":4,\"type\":\"VEC3\"},";
    json += "{\"bufferView\":1,\"componentType\":5126,\"count\":4,\"type\":\"VEC3\"},";
    json += "{\"bufferView\":2,\"componentType\":5126,\"count\":4,\"type\":\"VEC2\"},";
    json += "{\"bufferView\":3,\"componentType\":5121,\"count\":4,\"type\":\"VEC4\"},";
    json += "{\"bufferView\":4,\"componentType\":5126,\"count\":4,\"type\":\"VEC4\"},";
    json += "{\"bufferView\":5,\"componentType\":5123,\"count\":6,\"type\":\"SCALAR\"},";
    json += "{\"bufferView\":6,\"componentType\":5126,\"count\":2,\"type\":\"MAT4\"},";
    json += "{\"bufferView\":7,\"componentType\":5126,\"count\":2,\"type\":\"SCALAR\"},";
    json += "{\"bufferView\":8,\"componentType\":5126,\"count\":2,\"type\":\"VEC4\"},";
    json += "{\"bufferView\":9,\"componentType\":5126,\"count\":2,\"type\":\"VEC4\"}";
    json += "],\"images\":[{\"bufferView\":10,\"mimeType\":\"image/x-tga\"}],";
    json += "\"textures\":[{\"source\":0}],";
    json += "\"materials\":[{\"pbrMetallicRoughness\":{\"baseColorFactor\":[0.9,0.2,0.2,1],"
            "\"baseColorTexture\":{\"index\":0},\"metallicRoughnessTexture\":{\"index\":0},"
            "\"metallicFactor\":1.0,\"roughnessFactor\":1.0},\"emissiveFactor\":[0.5,0.2,0.0],"
            "\"emissiveTexture\":{\"index\":0}}],";
    json += "\"meshes\":[{\"name\":\"SkinnedBar\",\"primitives\":[{\"attributes\":{"
            "\"POSITION\":0,\"NORMAL\":1,\"TEXCOORD_0\":2,\"JOINTS_0\":3,\"WEIGHTS_0\":4},"
            "\"indices\":5,\"material\":0}]}],";
    json += "\"nodes\":[";
    json += "{\"name\":\"BarMesh\",\"mesh\":0,\"skin\":0},";
    json += "{\"name\":\"RootBone\",\"children\":[2]},";
    json += "{\"name\":\"TipBone\",\"translation\":[0,1,0]}";
    json += "],\"skins\":[{\"inverseBindMatrices\":6,\"joints\":[1,2]}],";
    json += "\"animations\":[";
    json += "{\"name\":\"Idle\",\"samplers\":[{\"input\":7,\"output\":8,\"interpolation\":\"LINEAR\"}],"
            "\"channels\":[{\"sampler\":0,\"target\":{\"node\":2,\"path\":\"rotation\"}}]},";
    json += "{\"name\":\"Bend90\",\"samplers\":[{\"input\":7,\"output\":9,\"interpolation\":\"LINEAR\"}],"
            "\"channels\":[{\"sampler\":0,\"target\":{\"node\":2,\"path\":\"rotation\"}}]}";
    json += "]}";
    while (json.size() % 4 != 0)
        json.push_back(' ');

    std::uint32_t totalLen = std::uint32_t(12 + 8 + json.size() + 8 + bin.size());
    std::vector<std::uint8_t> glb;
    auto pushU32 = [&](std::uint32_t v) {
        glb.push_back(std::uint8_t(v & 0xFF));
        glb.push_back(std::uint8_t((v >> 8) & 0xFF));
        glb.push_back(std::uint8_t((v >> 16) & 0xFF));
        glb.push_back(std::uint8_t((v >> 24) & 0xFF));
    };
    pushU32(0x46546C67u); // "glTF"
    pushU32(2u);
    pushU32(totalLen);
    pushU32(std::uint32_t(json.size()));
    pushU32(0x4E4F534Au); // "JSON"
    glb.insert(glb.end(), json.begin(), json.end());
    pushU32(std::uint32_t(bin.size()));
    pushU32(0x004E4942u); // "BIN\0"
    glb.insert(glb.end(), bin.begin(), bin.end());
    return glb;
}

void milestone2AssetsAndAnimation() {
    // 1. Quat & Mat4 round-trip math checks
    Quat qz = Quat::fromAxisAngle({0, 0, 1}, pi / 2);
    Vec3 rotX = qz.rotate({1, 0, 0});
    check(std::abs(rotX.x) < 1e-6 && std::abs(rotX.y - 1.) < 1e-6 && std::abs(rotX.z) < 1e-6,
          "Quat 90-deg Z rotation");
    Vec3 c0, c1, c2;
    qz.toBasis(c0, c1, c2);
    Quat qBack = Quat::fromBasis(c0, c1, c2);
    Vec3 rotX2 = qBack.rotate({1, 0, 0});
    check(length(rotX - rotX2) < 1e-6, "Quat toBasis/fromBasis round-trip");
    Mat4 aff = Mat4::fromColumns(c0 * 2., c1 * 3., c2 * .5, {4, -2, 7});
    Mat4 inv = aff.inverseAffine();
    Mat4 id = aff * inv;
    for (int i = 0; i < 16; ++i)
        check(std::abs(id.m[i] - (i % 5 == 0 ? 1. : 0.)) < 1e-6, "Mat4 inverseAffine");

    // 2. TextureLoader memory decode, flipY, sRGB/linear contract, glTF MR swizzle & bad input
    auto tga = makeTestTga2x2({{{{255, 0, 0, 255}}, {{0, 255, 0, 255}},
                                {{0, 0, 255, 255}}, {{255, 255, 0, 255}}}});
    auto alb = TextureLoader::loadAlbedoMemory(tga, false);
    check(alb.ok() && alb.value->srgb && alb.value->width == 2 && alb.value->height == 2 &&
              alb.value->pixels[0] == 255 && alb.value->pixels[1] == 0,
          "TextureLoader sRGB decode");
    auto linFlip = TextureLoader::loadLinearMemory(tga, true);
    check(linFlip.ok() && !linFlip.value->srgb && linFlip.value->pixels[0] == 0 &&
              linFlip.value->pixels[2] == 255,
          "TextureLoader linear flipY decode");
    auto swiz = TextureLoader::swizzleGltfMetallicRoughness(alb.value);
    // Pixel 1 was (0, 255, 0) -> swizzled R=255 (rough), G=0 (metal); pixel 2 was (0, 0, 255) -> R=0, G=255
    check(swiz && !swiz->srgb && swiz->pixels[4] == 255 && swiz->pixels[5] == 0 &&
              swiz->pixels[8] == 0 && swiz->pixels[9] == 255,
          "TextureLoader glTF metallicRoughness swizzle");
    std::uint8_t junk[4] = {1, 2, 3, 4};
    auto badTex = TextureLoader::loadAlbedoMemory(junk);
    check(!badTex && !badTex.error.empty(), "TextureLoader rejects corrupt bytes cleanly");

    // 3. ObjLoader + MTL multi-material quad & negative-index parsing
    const char *objSrc = R"(
o Crate
usemtl Wood
v -1 0 -1
v  1 0 -1
v  1 2 -1
v -1 2 -1
vt 0 0
vt 1 0
vt 1 1
vt 0 1
f -4/-4 -3/-3 -2/-2 -1/-1
o Trim
usemtl Brass
v 0 2 0
v 1 2 0
v 0 3 0
f 5 6 7
)";
    const char *mtlSrc = R"(
newmtl Wood
Kd 0.8 0.5 0.3
Ns 32
newmtl Brass
Kd 0.9 0.8 0.4
Pr 0.25
Pm 1.0
Ke 0.4 0.2 0.0
)";
    auto objRes = ModelLoader::loadObjMemory(objSrc, mtlSrc);
    check(objRes.ok() && objRes.value->subMeshes.size() == 2 && objRes.value->nodes.size() == 2,
          "ObjLoader multi-material submeshes and nodes");
    check(objRes.value->subMeshes[0].mesh->size() == 6 && objRes.value->subMeshes[0].uvs &&
              objRes.value->subMeshes[0].uvs->size() == 12,
          "ObjLoader quad fan triangulation and UVs");
    check(objRes.value->subMeshes[1].material &&
              std::abs(objRes.value->subMeshes[1].material->metallic - 1.f) < 1e-4f &&
              std::abs(objRes.value->subMeshes[1].material->roughness - .25f) < 1e-4f,
          "ObjLoader MTL PBR parameters");

    // 4. GltfLoader (.glb) + Skeleton + AnimationPlayer SLERP cross-fade & palette math
    auto glbBytes = buildTestSkinnedGlb();
    auto glbRes = ModelLoader::loadGlbMemory(glbBytes);
    check(glbRes.ok(), "GltfLoader binary GLB load");
    const auto &m = *glbRes.value;
    check(m.subMeshes.size() == 1 && m.skeletons.size() == 1 && m.clips.size() == 2,
          "GltfLoader parsed submesh, skeleton and 2 clips");
    check(m.subMeshes[0].material && m.subMeshes[0].material->customAlbedo &&
              m.subMeshes[0].material->customRoughness &&
              m.subMeshes[0].material->metallicRoughnessPacked &&
              m.subMeshes[0].material->customEmissive,
          "GltfLoader parsed embedded PBR textures and packed MR");

    Blank animStage;
    auto &hero = m.spawnInto(animStage, "Hero", {2, 0, 0});
    auto *player = hero.getBehavior<AnimationPlayer>();
    check(player != nullptr && player->clipNames().size() == 2,
          "ModelAsset::spawnInto attached AnimationPlayer");
    animStage.tick(1. / 60, {}); // Triggers onStart -> plays clip 0 ("Idle")
    auto *tipBone = player->findNode("TipBone");
    check(tipBone != nullptr, "AnimationPlayer::findNode locates named glTF bone");

    // Cross-fade from Idle (0 deg) to Bend90 (90 deg around +Z) over 0.2s
    check(player->play("Bend90", false, .2), "AnimationPlayer::play by name");
    animStage.tick(.1, {}); // Halfway blend -> ~45 deg around Z
    Quat midRot = *tipBone->transform.orientation;
    Vec3 midDir = midRot.rotate({0, 1, 0});
    check(std::abs(midDir.x - (-std::sin(pi / 4.))) < .05 &&
              std::abs(midDir.y - std::cos(pi / 4.)) < .05,
          "AnimationPlayer smooth SLERP cross-fade at 50%");

    animStage.tick(.15, {}); // Blend finished -> full 90 deg around Z
    // Find the skinned mesh child and verify palette[1] maps tip (0,2,0) -> (-1,1,0)
    Entity *skinnedEnt = player->findNode("BarMesh");
    check(skinnedEnt && skinnedEnt->skinnedMesh && skinnedEnt->skinnedMesh->palette.size() == 2,
          "SkinnedMeshComponent palette populated");
    Vec3 bentTip = skinnedEnt->skinnedMesh->palette[1].transformPoint({0, 2, 0});
    check(std::abs(bentTip.x - (-1.)) < 1e-4 && std::abs(bentTip.y - 1.) < 1e-4 &&
              std::abs(bentTip.z) < 1e-4,
          "Bone skinning palette transforms tip vertex 90 degrees around pivot");

    // 5. AssetCache deduplication + weak-pointer prune()
    auto tmpObj = std::filesystem::temp_directory_path() / "starta_m2_cache_test.obj";
    {
        std::ofstream out(tmpObj);
        out << "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n";
    }
    AssetCache cache;
    {
        auto a = cache.model(tmpObj);
        auto b = cache.model(tmpObj);
        check(a.ok() && b.ok() && a.value.get() == b.value.get() && cache.modelEntryCount() == 1,
              "AssetCache deduplicates repeated loads into one shared_ptr");
    }
    cache.prune();
    check(cache.modelEntryCount() == 0, "AssetCache::prune frees unreferenced entries");
    std::error_code ec;
    std::filesystem::remove(tmpObj, ec);
}

void milestone3TransparencyParticlesAtmosphere() {
    // 1. OBJ .mtl d/Tr transparency parsing
    const char *glassObj = "usemtl Glass\nv 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n";
    const char *glassMtl = "newmtl Glass\nKd 0.4 0.7 1.0\nd 0.35\n";
    auto objRes = ModelLoader::loadObjMemory(glassObj, glassMtl);
    check(objRes.ok() && objRes.value->subMeshes[0].material &&
              objRes.value->subMeshes[0].material->alphaMode == AlphaMode::Blend &&
              std::abs(objRes.value->subMeshes[0].material->opacity - 0.35f) < 1e-4f,
          "ObjLoader parses MTL d opacity into AlphaMode::Blend");

    // 2. Deterministic ParticleEmitterComponent (burst, floor bounce, expiration, repeatability)
    Blank sA, sB;
    auto makeEmitter = [](Scene &sc) -> Entity & {
        auto &e = sc.spawn("Sparks", {0, 1.5, 0});
        auto em = ParticleEmitterComponent::sparks(64);
        em.rate = 0.f;
        em.seed = 777;
        em.bounceFloor = true;
        em.floorY = 0.0;
        em.emitBurst(32);
        e.particles = em;
        return e;
    };
    auto &eA = makeEmitter(sA);
    auto &eB = makeEmitter(sB);
    for (int i = 0; i < 35; ++i) {
        sA.tick(1. / 60., {});
        sB.tick(1. / 60., {});
    }
    check(!eA.particles->live.empty() && eA.particles->live.size() == eB.particles->live.size(),
          "ParticleEmitterComponent bursts and simulates deterministically");
    for (size_t i = 0; i < eA.particles->live.size(); ++i) {
        check(length(eA.particles->live[i].position - eB.particles->live[i].position) < 1e-9,
              "Particle simulation bit-exact across identical seeds");
        check(eA.particles->live[i].position.y >= -1e-6,
              "Particle floor bounce prevents falling below floorY");
    }
    for (int i = 0; i < 120; ++i)
        sA.tick(1. / 60., {});
    check(eA.particles->live.empty(), "Burst particles expire cleanly after lifetimeMax");

    // 3. TrailComponent sampling and age expiration
    Blank trailStage;
    auto &comet = trailStage.spawn("Comet", {0, 1, 0});
    comet.trail.emplace();
    comet.trail->lifetime = 0.4f;
    comet.trail->minVertexDistance = 0.2f;
    for (int i = 0; i < 12; ++i) {
        comet.transform.position.x = i * 0.25;
        trailStage.tick(0.02, {});
    }
    check(comet.trail->points.size() >= 8, "TrailComponent records ribbon points as entity moves");
    comet.trail->emitting = false;
    for (int i = 0; i < 30; ++i)
        trailStage.tick(0.02, {});
    check(comet.trail->points.empty(), "TrailComponent expires points cleanly when stopped");

    // 4. TimeOfDay 24-hour atmosphere curve
    SceneLighting noon{}, sunset{}, midnight{};
    TimeOfDay::apply(noon, 12.0);
    TimeOfDay::apply(sunset, 18.1);
    TimeOfDay::apply(midnight, 0.0);
    check(noon.sunDirection.y > 0.85 && noon.sunIntensity > 0.9f, "TimeOfDay noon high bright sun");
    check(sunset.horizonColor.x > sunset.horizonColor.z * 1.5, "TimeOfDay sunset warm horizon");
    check(midnight.sunDirection.y < -0.5 && midnight.sunIntensity < 0.05f && midnight.nightStars,
          "TimeOfDay midnight dark sun and starfield enabled");
}

void milestone4UiInputAndSettings() {
    // 1. HudCanvas measurement & clipping commands
    check(HudCanvas::measureTextWidth("Hello", 2.f) == 58.f, "HudCanvas measureTextWidth exact");
    check(HudCanvas::measureTextHeight(2.f) == 14.f, "HudCanvas measureTextHeight exact");

    // 2. InputMap defaults, rebinding, serialization, conflict detection
    InputMap map = InputMap::defaults();
    check(map.find("Jump") && map.find("Jump")->primary == InputBinding{KeyCode::Space},
          "InputMap defaults Jump -> Space");
    map.bind("Dash", KeyCode::Q, GamepadButton::East);
    check(map.findConflict(KeyCode::Q) == "Dash", "InputMap conflict detection");
    map.rebind("Dash", 0, MouseButton::Right);
    check(map.find("Dash")->primary == InputBinding{MouseButton::Right}, "InputMap rebind mouse");
    check(InputBinding::parse(InputBinding{MouseButton::Right}.serialize()) ==
              InputBinding{MouseButton::Right},
          "InputBinding serialize/parse roundtrip mouse");
    check(InputBinding::parse(InputBinding{GamepadButton::South}.serialize()) ==
              InputBinding{GamepadButton::South},
          "InputBinding serialize/parse roundtrip gamepad");

    // 3. Radial deadzone & trigger calibration
    auto z = applyRadialDeadzone(0.08, 0.08, 0.15f);
    check(z.x == 0.0 && z.y == 0.0, "Radial deadzone suppresses noise inside radius");
    auto diag = applyRadialDeadzone(0.70710678, 0.70710678, 0.20f);
    check(std::abs(diag.x - diag.y) < 1e-6 && std::hypot(diag.x, diag.y) > 0.99,
          "Radial deadzone preserves isotropic full diagonal");
    TriggerCalibrator hidTrig;
    check(std::abs(hidTrig.normalize(-100.f)) < 1e-5f, "HID trigger resting at -100 normalizes to 0");
    check(std::abs(hidTrig.normalize(0.f) - 0.5f) < 1e-5f, "HID trigger halfway normalizes to 0.5");
    check(std::abs(hidTrig.normalize(100.f) - 1.f) < 1e-5f, "HID trigger full normalizes to 1.0");
    TriggerCalibrator xinputTrig;
    check(std::abs(xinputTrig.normalize(0.f)) < 1e-5f &&
              std::abs(xinputTrig.normalize(100.f) - 1.f) < 1e-5f,
          "XInput trigger 0..100 normalizes cleanly");

    // 4. Immediate-mode UiContext: button release-inside vs drag-out, toggle, slider drag, capture
    UiContext ui;
    HudCanvas canvas;
    bool flag = false;
    float speed = 0.5f;
    int clicks = 0;
    int modeIdx = 0;
    constexpr std::array<std::string_view, 3> opts{"Low", "Med", "High"};

    auto runUi = [&](UiInput in) {
        canvas.items.clear();
        ui.beginFrame(canvas, in);
        if (ui.buttonAt("btn", {20, 20, 120, 30}, "Click"))
            ++clicks;
        ui.toggleAt("tog", {20, 60, 160, 28}, "Bloom", flag);
        ui.sliderAt("sld", {20, 100, 200, 34}, "Speed", speed, 0.f, 2.f);
        ui.cycleAt("cyc", {20, 145, 220, 28}, "Quality", modeIdx, opts);
        ui.endFrame();
    };
    // Press inside button, release inside -> triggers once
    runUi({60, 35, true, true, false});
    check(clicks == 0 && ui.wantCaptureMouse(), "Button does not fire on press alone and captures mouse");
    runUi({60, 35, false, false, true});
    check(clicks == 1, "Button triggers cleanly on click-release inside bounds");
    // Press inside button, drag outside before release -> cancels
    runUi({60, 35, true, true, false});
    runUi({300, 300, false, false, true});
    check(clicks == 1, "Button cancels when released outside bounds");
    // Toggle flip
    runUi({80, 74, true, true, false});
    runUi({80, 74, false, false, true});
    check(flag, "Toggle flips boolean on click");
    // Slider drag continues even with vertical drift outside slider bounds
    runUi({20, 120, true, true, false});
    runUi({170, 260, true, false, false}); // 75% across [20..220] -> 1.5
    check(std::abs(speed - 1.5f) < 0.05f, "Slider tracks horizontal drag despite vertical drift");
    runUi({170, 260, false, false, true});
    // Cycle forward
    runUi({225, 159, true, true, false});
    runUi({225, 159, false, false, true});
    check(modeIdx == 1, "Cycle advances option index");
    check(ui.wantsMouseAt(60, 35) && !ui.wantsMouseAt(500, 500),
          "wantsMouseAt accurately distinguishes UI bounds vs world");

    // 5. SettingsMenu & SettingsCodec roundtrip + corrupt-line resilience
    GraphicsSettings gfx;
    gfx.renderScale = 0.75f;
    gfx.antialiasing = Antialiasing::Msaa4;
    gfx.vsync = false;
    gfx.frameCap = 120;
    gfx.depthPrePass = true;
    SettingsAudioState aud;
    aud.volumes[0] = 0.8f;
    aud.muted[2] = true;
    aud.reverb = ReverbPreset::Hall;
    map.mouseSensitivity = 1.75f;
    map.invertLookY = true;
    map.gamepadDeadzone = 0.22f;

    std::string cfg = SettingsCodec::serialize(gfx, aud, map) + "\n# comment\ngarbage_line_no_eq\n";
    GraphicsSettings gfx2;
    SettingsAudioState aud2;
    InputMap map2 = InputMap::defaults();
    check(SettingsCodec::parse(cfg, gfx2, aud2, map2), "SettingsCodec parses serialized config");
    check(std::abs(gfx2.renderScale - 0.75f) < 1e-4f && gfx2.antialiasing == Antialiasing::Msaa4 &&
              !gfx2.vsync && gfx2.frameCap == 120 && gfx2.depthPrePass,
          "SettingsCodec roundtrips GraphicsSettings");
    check(std::abs(aud2.volumes[0] - 0.8f) < 1e-4f && aud2.muted[2] &&
              aud2.reverb == ReverbPreset::Hall,
          "SettingsCodec roundtrips Audio settings");
    check(std::abs(map2.mouseSensitivity - 1.75f) < 1e-4f && map2.invertLookY &&
              std::abs(map2.gamepadDeadzone - 0.22f) < 1e-4f &&
              map2.find("Dash") && map2.find("Dash")->primary == InputBinding{MouseButton::Right},
          "SettingsCodec roundtrips Controls and custom InputMap bindings");

    // Headless SettingsMenu draw + key-rebind capture + strict 0-overlap / 0-clip layout audit
    SettingsMenu menu;
    menu.open = true;
    check(!menu.pauseSimulation, "SettingsMenu keeps world running live behind overlay by default");
    menu.listeningAction = "Jump";
    menu.listeningSlot = 0;
    check(menu.applyCapturedBinding(map2, KeyCode::F) && !menu.isListening() &&
              map2.find("Jump")->primary == InputBinding{KeyCode::F},
          "SettingsMenu applies captured key rebind cleanly");

    auto assertNoTextOverlapsOrClips = [&](const HudCanvas &c) {
        struct Box { float x0, y0, x1, y1; };
        std::vector<Box> boxes;
        std::vector<Box> clips;
        for (const auto &it : c.items) {
            if (it.kind == HudItemKind::PushClip) {
                Box cl{it.x, it.y, it.x + it.w, it.y + it.h};
                if (!clips.empty()) {
                    cl.x0 = std::max(cl.x0, clips.back().x0);
                    cl.y0 = std::max(cl.y0, clips.back().y0);
                    cl.x1 = std::min(cl.x1, clips.back().x1);
                    cl.y1 = std::min(cl.y1, clips.back().y1);
                }
                clips.push_back(cl);
            } else if (it.kind == HudItemKind::PopClip) {
                if (!clips.empty())
                    clips.pop_back();
            } else if (it.kind == HudItemKind::Text && !it.label.empty()) {
                float tw = HudCanvas::measureTextWidth(it.label, it.scale);
                float th = 8.f * it.scale;
                Box tb{it.x, it.y, it.x + tw, it.y + th};
                if (!clips.empty()) {
                    const auto &cl = clips.back();
                    check(tb.x0 >= cl.x0 - 1.f && tb.x1 <= cl.x1 + 1.f &&
                              tb.y0 >= cl.y0 - 1.f && tb.y1 <= cl.y1 + 1.f,
                          "UI text clipped outside its panel bounds");
                }
                boxes.push_back(tb);
            }
        }
        for (size_t i = 0; i < boxes.size(); ++i) {
            for (size_t j = i + 1; j < boxes.size(); ++j) {
                const auto &a = boxes[i], &b = boxes[j];
                bool overlaps = a.x0 < b.x1 && a.x1 > b.x0 && a.y0 < b.y1 && a.y1 > b.y0;
                check(!overlaps, "UI text bounding boxes must never overlap");
            }
        }
    };

    std::optional<float> chosenScale = 1.f;
    Antialiasing chosenAa = Antialiasing::Off;
    bool statsOverlay = false;
    SceneLighting lighting;
    lighting.shadows = true;
    lighting.post.bloom = true;
    lighting.post.ambientOcclusion = true;
    gfx2.dynamicResolution = true;
    gfx2.vsync = false;
    gfx2.settingsPath = "starta.cfg";
    for (int tab = 0; tab < 4; ++tab) {
        menu.activeTab = tab;
        canvas.items.clear();
        ui.beginFrame(canvas, {590, 370, false, false, false, 0.f, false, false, false, false, false,
                               1280.f, 760.f});
        menu.draw(ui, gfx2, chosenScale, chosenAa, statsOverlay, lighting, aud2, map2, true,
                  "Test Pad");
        ui.endFrame();
        check(canvas.items.size() > 15, "SettingsMenu emits rich UI items for all 4 tabs");
        assertNoTextOverlapsOrClips(canvas);
    }
}
} // namespace
int main() {
    try {
        lifecycle();
        rayTests();
        streamedScene();
        milestone2AssetsAndAnimation();
        milestone3TransparencyParticlesAtmosphere();
        milestone4UiInputAndSettings();
        std::cout << "PASS scene lifecycle, contacts, camera, raycasts, stream disposal, "
                     "v0.3 M2 asset loaders/skinning, v0.3 M3 transparency/particles/trails/ToD, "
                     "and v0.3 M4 UI/InputMap/Gamepad/Settings\n";
    } catch (const std::exception &e) {
        std::cerr << "FAIL " << e.what() << '\n';
        return 1;
    }
}
