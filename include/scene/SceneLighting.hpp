#pragma once
#include "core/Math.hpp"
namespace starta {
/// Direction points from a surface toward the sun. Shadow range is the half-width in world units.
struct SceneLighting {
    Vec3 sunDirection{-.6,.82,.35};
    Vec3 sunColor{1,.91,.78};
    float sunIntensity=.83f;
    Vec3 ambient{.34,.38,.43};
    bool shadows=true;
    float shadowRange=48;
};
}
