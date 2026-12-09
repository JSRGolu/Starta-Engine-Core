#pragma once
#include "physics/Ray.hpp"
#include "render/Camera.hpp"
#include "render/FrameSize.hpp"
#include "render/Projection.hpp"
#include <cstdint>

namespace starta {
class Scene;
class Entity;

enum class CameraMode { FirstPerson, ThirdPerson, TopDown };

class CameraRig {
    bool initialized = false;
    double activeDistance = -1.0;

  public:
    Camera camera;
    /// Used by the renderer and by picking, so both always agree.
    Projection projection;
    CameraMode mode = CameraMode::FirstPerson;
    Vec3 followOffset{0, 4, 7}, overheadOffset{0, 17, 10};
    double eyeHeight = .67;

    // Milestone 5: opt-in third-person sphereCast wall collision avoidance.
    bool avoidCollisions = false;
    double collisionRadius = 0.30;
    double minFollowDistance = 1.1;
    double pullInSpeed = 22.0;
    double recoverSpeed = 6.0;
    std::uint32_t collisionMask = (1u << 0) | (1u << 1) | (1u << 6); // Default | World | CameraBlock
    Vec3 pivotOffset{0, 1.0, 0};

    void follow(Vec3 position, double dt);
    void follow(Vec3 position, double dt, const Scene *scene, const Entity *ignore = nullptr);
    /// x and y are window coordinates from the top left; width and height are the window size.
    Ray screenToWorldRay(double x, double y, unsigned width, unsigned height) const;
    /// Window coordinates, with the aspect ratio taken from the frame's drawable size.
    Ray screenToWorldRay(double x, double y, const FrameSize &) const;
};
} // namespace starta
