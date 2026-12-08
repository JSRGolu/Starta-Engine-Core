#pragma once
#include "game/HudCanvas.hpp"
#include "pcg/TemporalEngine.hpp"
#include "render/Camera.hpp"
#include "render/FrameSize.hpp"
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
    void flush(const FrameSize &);

  public:
    explicit HudOverlay(GlFunctions &);
    /// Canvas coordinates are in window units; width and height are both window and pixel size.
    void draw(const HudCanvas &, unsigned width, unsigned height);
    /// Draws at frame.drawable pixels into the bound framebuffer, laid out in window units.
    void draw(const HudCanvas &, const FrameSize &);
    void observe(WorldState &, TemporalEngine &);
    void draw(unsigned width, unsigned height, const Camera &, int fps, bool captured, bool flying,
              const char *biome, const SeedEditor &);
};
} // namespace starta
