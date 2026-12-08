#pragma once
#include "render/FrameSize.hpp"
#include "render/GlFunctions.hpp"
namespace starta {
/// An off-screen color + depth framebuffer owned by the current graphics context.
/// The world is drawn here at scene resolution, then presented at drawable resolution.
class RenderTarget {
    GlFunctions &gl;
    GLuint framebuffer = 0, color = 0, depth = 0;
    PixelSize extent;
    unsigned generations = 0;
    void release();

  public:
    explicit RenderTarget(GlFunctions &);
    ~RenderTarget();
    RenderTarget(const RenderTarget &) = delete;
    RenderTarget &operator=(const RenderTarget &) = delete;
    /// Reallocates only when the size changes; the previous objects are deleted first.
    /// Returns true when storage was (re)created. An empty size releases everything.
    bool resize(PixelSize);
    /// Binds the target for drawing and sets the viewport to its full size.
    void bind() const;
    /// Copies the color image into `destination`, filtering when the sizes differ.
    void present(GLuint destination, PixelSize destinationSize) const;
    PixelSize size() const { return extent; }
    unsigned generation() const { return generations; }
    GLuint colorTexture() const { return color; }
    /// Approximate GPU memory: RGBA8 color plus 32-bit depth storage.
    std::size_t bytes() const { return std::size_t(extent.x) * extent.y * 8; }
};
} // namespace starta
