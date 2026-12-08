#pragma once
#include "game/HudCanvas.hpp"
#include "pcg/TemporalEngine.hpp"
#include "render/Camera.hpp"
#include "render/GpuMesh.hpp"
#include "render/SeedEditor.hpp"
#include "render/ShaderProgram.hpp"
namespace starta {
/// Pixel-aligned OpenGL overlay using a built-in bitmap alphabet, without external assets.
class HudOverlay {
    std::vector<Subscription> connections;
    Seeds seeds;
    unsigned epoch = 0;
    int chunks = 0;
    ShaderProgram program;
    GpuMesh gpu;
    Mesh vertices;
    void rect(float x, float y, float w, float h, Vec3 color);
    void text(float x, float y, const std::string &, float scale, Vec3 color);

  public:
    explicit HudOverlay(GlFunctions &);
    void draw(const HudCanvas &, unsigned width, unsigned height);
    void observe(WorldState &, TemporalEngine &);
    void draw(unsigned width, unsigned height, const Camera &, int fps, bool captured, bool flying,
              const char *biome, const SeedEditor &);
};
} // namespace starta
