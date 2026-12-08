#pragma once
#include "mesh/MarchingCubes.hpp"
#include "render/MaterialAsset.hpp"
#include <memory>
#include <vector>
namespace starta {
using MeshAsset = std::shared_ptr<const Mesh>;
struct LodLevel {
    MeshAsset mesh;
    float maxDistance = 0; // Use this mesh when camera distance <= maxDistance (sorted ascending).
};
struct MeshComponent {
    MeshAsset asset;
    Vec3 tint{1, 1, 1};
    float emission = 0;
    bool visible = true;
    bool castsShadow = true;
    MaterialPtr material;            // Optional PBR material & texture (v0.2+)
    bool doubleSided = false;        // Disable back-face culling when true (v0.3+)
    float maxDrawDistance = 0;       // 0 = unlimited; cull entity beyond this distance (v0.3+)
    float shadowMaxDistance = 0;     // 0 = unlimited; skip shadow pass beyond this distance (v0.3+)
    std::vector<LodLevel> lods;      // Optional ascending distance LOD overrides (v0.3+)

    /// Selects the active mesh for a given camera distance.
    const MeshAsset &selectLod(double distance) const {
        for (const auto &lod : lods)
            if (lod.mesh && distance <= double(lod.maxDistance))
                return lod.mesh;
        return asset;
    }
};
} // namespace starta
