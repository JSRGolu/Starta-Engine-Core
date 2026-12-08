#pragma once
#include "physics/Ray.hpp"
#include "render/Camera.hpp"
namespace starta {
enum class CameraMode { FirstPerson, ThirdPerson, TopDown };
class CameraRig {
    bool initialized = false;

  public:
    Camera camera;
    CameraMode mode = CameraMode::FirstPerson;
    Vec3 followOffset{0, 4, 7}, overheadOffset{0, 17, 10};
    double eyeHeight = .67;
    void follow(Vec3 position, double dt);
    Ray screenToWorldRay(double x, double y, unsigned width, unsigned height) const;
};
} // namespace starta
