#pragma once
#include "core/Math.hpp"
namespace starta {
/// Direction points from a surface toward the sun. Shadow range is the half-width in world units.
struct SceneLighting {
    Vec3 sunDirection{-.6,.82,.35};
    Vec3 sunColor{1,.91,.78};
    float sunIntensity=.83f;
    Vec3 ambient{.24,.29,.36};
    bool shadows=true;
    float shadowRange=48;
    Vec3 groundFill{.09,.075,.065};
    // Linear-light environment colors. Horizon also supplies the fog color.
    Vec3 horizonColor{.48,.57,.60}, zenithColor{.12,.30,.48};
    float fogDistanceScale=1.f;
};
}
