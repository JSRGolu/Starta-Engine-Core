#include "scene/Scene.hpp"
namespace starta {
Scene::~Scene() { objects.clear(); }
Entity &Scene::spawn(std::string name, Vec3 position) {
    auto e = std::unique_ptr<Entity>(new Entity(*this, next++, std::move(name)));
    e->transform.position = position;
    objects.push_back(std::move(e));
    return *objects.back();
}
Entity *Scene::find(std::uint64_t id) const {
    for (auto &e : objects)
        if (e->active() && e->id == id)
            return e.get();
    return nullptr;
}
void Scene::enableWorld(Seeds seeds, int radius, int budget) {
    if (procedural)
        throw std::logic_error("World already attached");
    procedural = std::make_unique<ProceduralWorld>(terrain, seeds, radius, budget);
}
void Scene::startScripts() {
    auto count = objects.size();
    for (size_t i = 0; i < count; ++i) {
        auto &e = *objects[i];
        if (e.active() && e.script && !e.script->started) {
            e.script->started = true;
            e.script->onStart();
        }
    }
}
void Scene::fixed(double dt) {
    startScripts();
    for (auto &e : objects)
        if (e->active() && e->body)
            e->transform.snapshot();
    auto count = objects.size();
    for (size_t i = 0; i < count; ++i) {
        auto &e = *objects[i];
        if (e.active() && e.script && e.script->started)
            e.script->onFixedUpdate(dt);
    }
    simulate(dt);
}
void Scene::tick(double dt, const GameInput &frame) {
    if (!std::isfinite(dt) || dt < 0)
        throw std::invalid_argument("Invalid frame delta");
    dt = std::min(dt, .2);
    input = frame;
    startScripts();
    if (procedural)
        procedural->update(rig.camera.position, dt);
    onUpdate(dt);
    auto count = objects.size();
    for (size_t i = 0; i < count; ++i) {
        auto &e = *objects[i];
        if (e.active() && e.script && e.script->started)
            e.script->onUpdate(dt);
    }
    clock.advance(dt, [&](double step) { fixed(step); });
    if (auto target = find(cameraTarget)) {
        auto pos = interpolateTransforms ? target->transform.interpolated(clock.alpha()).position
                                         : target->transform.position;
        rig.follow(pos, dt);
    }
    std::erase_if(objects, [](const auto &e) { return !e->active(); });
}
} // namespace starta
