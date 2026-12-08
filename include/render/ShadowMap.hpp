#pragma once
#include "render/GlFunctions.hpp"
namespace starta {
/// A depth-only render target owned by the current graphics context.
class ShadowMap {
    GlFunctions &gl;
    GLuint framebuffer=0, texture=0;
public:
    static constexpr GLsizei resolution=1024;
    explicit ShadowMap(GlFunctions &);
    ~ShadowMap();
    ShadowMap(const ShadowMap&)=delete;
    ShadowMap& operator=(const ShadowMap&)=delete;
    void begin() const;
    void sample() const;
};
}
