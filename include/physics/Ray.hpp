#pragma once
#include "core/Math.hpp"
namespace starta {
class Entity;
struct Ray {
    Vec3 origin, direction;
};
struct RayHit {
    Entity *entity;
    Vec3 point, normal;
    double distance;
};
} // namespace starta
