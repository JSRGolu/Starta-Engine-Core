#pragma once
#include "mesh/MarchingCubes.hpp"
#include "render/MaterialAsset.hpp"
#include <memory>
namespace starta {
using MeshAsset = std::shared_ptr<const Mesh>;
struct MeshComponent {
    MeshAsset asset;
    Vec3 tint{1, 1, 1};
    float emission = 0;
    bool visible = true;
    bool castsShadow = true;
    MaterialPtr material; // Optional PBR material & texture (Milestone C+)
};
} // namespace starta
