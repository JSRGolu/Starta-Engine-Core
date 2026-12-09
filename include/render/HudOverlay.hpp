#pragma once
#include "core/WorldState.hpp"
#include "game/HudCanvas.hpp"
#include "pcg/TemporalEngine.hpp"
#include "render/Camera.hpp"
#include "render/FrameSize.hpp"
#include "render/GlFunctions.hpp"
#include "render/SeedEditor.hpp"
#include "render/ShaderProgram.hpp"
#include <vector>

namespace starta {

/// Native-resolution OpenGL 3.3 Core 2D UI & HUD renderer with full-ASCII crisp font atlas,
/// analytical SDF rounded/bordered panels, alpha blending, and Retina-aware scissor clipping.
class HudOverlay {
    struct UiVertex {
        float x, y;
        float u, v;
        float r, g, b, a;
        float p0, p1, p2, p3; // halfW, halfH, radius, borderWidth (p0 < 0 => font atlas)
        float br, bg, bb, ba; // border RGBA
    };
    struct ClipRect {
        float x = 0, y = 0, w = 0, h = 0;
    };
    struct Batch {
        GLint first = 0;
        GLsizei count = 0;
        bool clipped = false;
        ClipRect clip{};
    };

    GlFunctions &gl;
    std::vector<Subscription> connections;
    Seeds seeds;
    unsigned epoch = 0;
    int chunks = 0;

    ShaderProgram program;
    GLuint vao = 0;
    GLuint vbo = 0;
    GLuint fontAtlas = 0;

    std::vector<UiVertex> vertices;
    std::vector<Batch> batches;
    std::vector<ClipRect> clipStack;

    void buildFontAtlas();
    void beginBatch();
    void pushQuad(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1,
                  Vec3 color, float alpha, float p0, float p1, float p2, float p3,
                  Vec3 borderColor = {}, float borderAlpha = 0.f);
    void rect(float x, float y, float w, float h, Vec3 color, float alpha = 1.f);
    void roundedRect(float x, float y, float w, float h, Vec3 color, float alpha, float radius,
                     float borderWidth, Vec3 borderColor, float borderAlpha);
    void line(float x0, float y0, float x1, float y1, float thickness, Vec3 color, float alpha);
    void glyphQuad(float x, float y, int slot, float scale, Vec3 color, float alpha);
    void text(float x, float y, const std::string &, float scale, Vec3 color, float alpha = 1.f);
    void flush(const FrameSize &);

  public:
    explicit HudOverlay(GlFunctions &);
    ~HudOverlay();
    HudOverlay(const HudOverlay &) = delete;
    HudOverlay &operator=(const HudOverlay &) = delete;

    /// Canvas coordinates are in window units; width and height are both window and pixel size.
    void draw(const HudCanvas &, unsigned width, unsigned height);
    /// Draws at frame.drawable pixels into the bound framebuffer, laid out in window units.
    void draw(const HudCanvas &, const FrameSize &);
    void observe(WorldState &, TemporalEngine &);
    void draw(unsigned width, unsigned height, const Camera &, int fps, bool captured, bool flying,
              const char *biome, const SeedEditor &);
};

} // namespace starta
