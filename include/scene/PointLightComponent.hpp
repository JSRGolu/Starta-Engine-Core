#pragma once
#include "core/Math.hpp"
namespace starta {
/// An omnidirectional light centered at the owning entity's position.
struct PointLightComponent {
    Vec3 color{1,1,1};
    float intensity=1, range=8;
};
}
