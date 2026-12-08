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
    return projection.ray(camera, 2 * x / w - 1, 1 - 2 * y / h, double(w) / h);
}
Ray CameraRig::screenToWorldRay(double x, double y, const FrameSize &frame) const {
    return projection.ray(camera, frame.ndcX(x), frame.ndcY(y), frame.aspect);
}
} // namespace starta
