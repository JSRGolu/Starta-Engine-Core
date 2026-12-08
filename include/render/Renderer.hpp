#pragma once
#include "core/EventQueue.hpp"
#include "mesh/ChunkMesher.hpp"
#include "physics/RigidBody.hpp"
#include "render/Camera.hpp"
#include "render/FrameSize.hpp"
#include "render/FrameStats.hpp"
#include "render/GpuMesh.hpp"
#include "render/Projection.hpp"
#include "render/RenderTarget.hpp"
#include "render/ShaderProgram.hpp"
#include "render/ShadowMap.hpp"
#include "render/SkyProbe.hpp"
#include "render/TextureCache.hpp"
#include "scene/MeshComponent.hpp"
#include "scene/SceneLighting.hpp"
#include <cstdint>
#include <map>
#include <memory>
namespace starta {
/// Manages streamed geometry, materials, shadows and reflections on the context thread and draws
/// camera-relative frames.
class Scene;
class Renderer {
    struct LightBasis {
        Vec3 x, y, z, snap;
        double range = 48;
    };
    struct Vec4Clip {
        float x = 0, y = 0, z = 0, w = 1;
    };
    EventQueue retirements;
    std::vector<Subscription> connections;
    GlFunctions &gl;
    ShaderProgram scene, sky, depthOnly;
    ShadowMap shadowMap;
    SkyProbe skyProbe;
    TextureCache textures;
    RenderTarget planarTarget;
    std::map<std::uint64_t, std::unique_ptr<SkyProbe>> localProbes;
    GpuMesh sphere, box, skyTriangle;
    std::map<MeshAsset, GpuMesh, std::owner_less<MeshAsset>> assets;
    std::unordered_map<Coord, GpuMesh, CoordHash> tiles;
    std::uint64_t terrainSeed = 0;
    unsigned planarCounter = 0;
    bool hasPlanarImage = false;
    double elapsedTime = 0;

    void draw(const GpuMesh &);
    void uploadLights(const Camera &, Vec3 forward, const Scene *);
    void drawGeometry(ShaderProgram &, const Camera &, std::span<const RigidBody>, const Scene *,
                      bool depthPass, const LightBasis *cullBasis, bool skipPlanar,
                      bool forcePbr, const SkyProbe *activeLocalProbe, Vec3 localProbePos,
                      float localProbeRadius, float localProbeIntensity);
    void renderPass(const Camera &, Vec3 forward, Vec3 right, std::span<const RigidBody>,
                    PixelSize viewport, double aspect, const Projection &, int radius, bool wire,
                    const Scene *, bool outputLinear, bool allowPbr, bool skipPlanar,
                    Vec4Clip clipPlane, bool useClipPlane, bool useShadows);
    void updateLocalProbes(const Scene *, std::span<const RigidBody>, int radius);
    void updatePlanarReflection(const Camera &, std::span<const RigidBody>, PixelSize sceneSize,
                                double aspect, const Projection &, int radius, const Scene *,
                                double waterY);
    void renderView(const Camera &, std::span<const RigidBody>, PixelSize viewport, double aspect,
                    int radius, bool wire, const Scene *);

  public:
    SceneLighting defaultLighting; // Used by direct renderer clients without a Scene.
    Projection defaultProjection;  // Likewise; a Scene supplies rig.projection.
    FrameStats *stats = nullptr;   // Optional pass timing and draw-call counting.
    /// When true, sky and geometry output linear HDR values (for PresentPass) and enable PBR.
    /// Defaults to false so direct Renderer::render() callers remain display-encoded.
    bool linearOutput = false;

    explicit Renderer(GlFunctions &);
    void observe(WorldState &);
    void cleanup(std::size_t budget) { retirements.dispatch(budget); }
    void upload(Coord, const Mesh &);
    void release(Coord);
    /// Advances animation clock (e.g. subtle planar water ripples).
    void advanceTime(double dt) { elapsedTime += dt; }
    /// Draws into the bound framebuffer with a viewport of width x height.
    void render(const Camera &, std::span<const RigidBody>, unsigned width, unsigned height,
                int radius, bool wire, const Scene *entities = nullptr);
    /// Draws into the bound framebuffer at frame.scene pixels, using the drawable aspect ratio.
    void render(const Camera &, std::span<const RigidBody>, const FrameSize &frame, int radius,
                bool wire, const Scene *entities = nullptr);
    size_t resident() const { return tiles.size(); }
    /// Approximate GPU memory owned by shadow maps, probes and planar reflection targets.
    std::size_t auxTargetBytes() const;
};
} // namespace starta
