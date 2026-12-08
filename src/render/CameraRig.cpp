#include "render/CameraRig.hpp"
namespace starta {
void CameraRig::follow(Vec3 target, double dt) {
    if (mode == CameraMode::FirstPerson) {
        camera.position = target + Vec3{0, eyeHeight, 0};
        initialized = false;
        return;
    }
    auto goal = target + (mode == CameraMode::TopDown ? overheadOffset : followOffset);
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
    auto f = camera.forward(), r = camera.right(), u = cross(r, f);
    return {camera.position,
            unit(f + r * ((2 * x / w - 1) * w / h / 1.57) + u * ((1 - 2 * y / h) / 1.57))};
}
} // namespace starta
