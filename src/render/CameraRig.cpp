#include "render/CameraRig.hpp"
#include "scene/Scene.hpp"
#include <algorithm>
#include <cmath>

namespace starta {

void CameraRig::follow(Vec3 target, double dt) { follow(target, dt, nullptr, nullptr); }

void CameraRig::follow(Vec3 target, double dt, const Scene *scene, const Entity *ignore) {
    if (mode == CameraMode::FirstPerson) {
        camera.position = target + Vec3{0, eyeHeight, 0};
        initialized = false;
        activeDistance = -1.0;
        return;
    }

    auto offset = mode == CameraMode::TopDown ? overheadOffset : followOffset;
    Vec3 goal = target + offset;

    if (avoidCollisions && mode == CameraMode::ThirdPerson && scene) {
        Vec3 pivot = target + pivotOffset;
        Vec3 arm = goal - pivot;
        double desiredDist = length(arm);
        if (desiredDist > 1e-4) {
            Vec3 dir = arm * (1.0 / desiredDist);
            double allowedDist = desiredDist;
            if (auto hit = scene->physics.sphereCast(*scene, {pivot, dir}, collisionRadius,
                                                     desiredDist, ignore, false, collisionMask)) {
                allowedDist = std::max(minFollowDistance, hit->distance - 0.05);
            }
            if (!initialized || activeDistance < 0.0) {
                activeDistance = allowedDist;
            } else {
                double rate = allowedDist < activeDistance ? pullInSpeed : recoverSpeed;
                double blend = 1.0 - std::exp(-rate * std::max(0.0, dt));
                activeDistance += (allowedDist - activeDistance) * blend;
            }
            goal = pivot + dir * activeDistance;
            camera.position = goal;
            initialized = true;
            auto lookDir = unit(pivot - camera.position, {0, -1, 0});
            camera.yaw = std::atan2(lookDir.x, -lookDir.z);
            camera.pitch = std::asin(std::clamp(lookDir.y, -1., 1.));
            return;
        }
    }

    activeDistance = -1.0;
    camera.position =
        initialized ? camera.position + (goal - camera.position) * (1 - std::exp(-10 * dt)) : goal;
    initialized = true;
    auto dir = unit(target - camera.position, {0, -1, 0});
    camera.yaw = std::atan2(dir.x, -dir.z);
    camera.pitch = std::asin(std::clamp(dir.y, -1., 1.));
}

Ray CameraRig::screenToWorldRay(double x, double y, unsigned w, unsigned h) const {
    w = std::max(1u, w);
    h = std::max(1u, h);
    return projection.ray(camera, 2 * x / w - 1, 1 - 2 * y / h, double(w) / h);
}

Ray CameraRig::screenToWorldRay(double x, double y, const FrameSize &frame) const {
    return projection.ray(camera, frame.ndcX(x), frame.ndcY(y), frame.aspect);
}

} // namespace starta
