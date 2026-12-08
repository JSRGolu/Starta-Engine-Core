#pragma once
#include "physics/Ray.hpp"
#include "render/Camera.hpp"
#include "render/FrameSize.hpp"
#include "render/Projection.hpp"
namespace starta {
enum class CameraMode { FirstPerson, ThirdPerson, TopDown };
class CameraRig {
    bool initialized = false;

  public:
    Camera camera;
    /// Used by the renderer and by picking, so both always agree.
    Projection projection;
    CameraMode mode = CameraMode::FirstPerson;
    Vec3 followOffset{0, 4, 7}, overheadOffset{0, 17, 10};
    double eyeHeight = .67;
    void follow(Vec3 position, double dt);
    /// x and y are window coordinates from the top left; width and height are the window size.
    Ray screenToWorldRay(double x, double y, unsigned width, unsigned height) const;
    /// Window coordinates, with the aspect ratio taken from the frame's drawable size.
    Ray screenToWorldRay(double x, double y, const FrameSize &) const;
};
} // namespace starta
