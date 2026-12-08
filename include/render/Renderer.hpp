#pragma once
#include "core/EventQueue.hpp"
#include "mesh/ChunkMesher.hpp"
#include "physics/RigidBody.hpp"
#include "render/Camera.hpp"
#include "render/FrameSize.hpp"
#include "render/FrameStats.hpp"
#include "render/GpuMesh.hpp"
#include "render/Projection.hpp"
#include "render/ShaderProgram.hpp"
#include "render/ShadowMap.hpp"
#include "scene/SceneLighting.hpp"
#include "scene/MeshComponent.hpp"
#include <map>
namespace starta {
/// Manages streamed geometry on the context thread and draws camera-relative frames.
class Scene;
class Renderer {
    EventQueue retirements;
    std::vector<Subscription> connections;
    GlFunctions &gl;
    ShaderProgram scene, sky, depthOnly;
    ShadowMap shadowMap;
    void drawGeometry(ShaderProgram &, const Camera &, std::span<const RigidBody>, const Scene *, bool depthPass);
    void draw(const GpuMesh &);
    void renderView(const Camera &, std::span<const RigidBody>, PixelSize viewport, double aspect,
                    int radius, bool wire, const Scene *);
    GpuMesh sphere, box, skyTriangle;
    std::map<MeshAsset, GpuMesh, std::owner_less<MeshAsset>> assets;
    std::unordered_map<Coord, GpuMesh, CoordHash> tiles;

  public:
    SceneLighting defaultLighting; // Used by direct renderer clients without a Scene.
    Projection defaultProjection;  // Likewise; a Scene supplies rig.projection.
    FrameStats *stats = nullptr;   // Optional pass timing and draw-call counting.
    explicit Renderer(GlFunctions &);
    void observe(WorldState &);
    void cleanup(std::size_t budget) { retirements.dispatch(budget); }
    void upload(Coord, const Mesh &);
    void release(Coord);
    /// Draws into the bound framebuffer with a viewport of width x height.
    void render(const Camera &, std::span<const RigidBody>, unsigned width, unsigned height,
                int radius, bool wire, const Scene *entities = nullptr);
    /// Draws into the bound framebuffer at frame.scene pixels, using the drawable aspect ratio.
    void render(const Camera &, std::span<const RigidBody>, const FrameSize &frame, int radius,
                bool wire, const Scene *entities = nullptr);
    size_t resident() const { return tiles.size(); }
};
} // namespace starta
