#include "render/RenderTarget.hpp"
#include <stdexcept>
namespace starta {
RenderTarget::RenderTarget(GlFunctions &api) : gl(api) {}
RenderTarget::~RenderTarget() { release(); }
void RenderTarget::release() {
    if (framebuffer)
        gl.DeleteFramebuffers(1, &framebuffer);
    if (color)
        glDeleteTextures(1, &color);
    if (depth)
        gl.DeleteRenderbuffers(1, &depth);
    framebuffer = color = depth = 0;
    extent = {};
}
bool RenderTarget::resize(PixelSize size) {
    if (size == extent && (framebuffer || size.empty()))
        return false;
    release();
    if (size.empty())
        return true;
    GLint draw, read, texture, renderbuffer;
    glGetIntegerv(DrawFramebufferBinding, &draw);
    glGetIntegerv(ReadFramebufferBinding, &read);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture);
    glGetIntegerv(0x8CA7, &renderbuffer); // GL_RENDERBUFFER_BINDING
    glGenTextures(1, &color);
    glBindTexture(GL_TEXTURE_2D, color);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, GLsizei(size.x), GLsizei(size.y), 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, 0x812F); // GL_CLAMP_TO_EDGE
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, 0x812F);
    gl.GenRenderbuffers(1, &depth);
    gl.BindRenderbuffer(RenderbufferTarget, depth);
    gl.RenderbufferStorage(RenderbufferTarget, DepthComponent24, GLsizei(size.x),
                           GLsizei(size.y));
    gl.GenFramebuffers(1, &framebuffer);
    gl.BindFramebuffer(FramebufferTarget, framebuffer);
    gl.FramebufferTexture2D(FramebufferTarget, ColorAttachment0, GL_TEXTURE_2D, color, 0);
    gl.FramebufferRenderbuffer(FramebufferTarget, DepthAttachment, RenderbufferTarget, depth);
    auto status = gl.CheckFramebufferStatus(FramebufferTarget);
    gl.BindFramebuffer(DrawFramebuffer, GLuint(draw));
    gl.BindFramebuffer(ReadFramebuffer, GLuint(read));
    glBindTexture(GL_TEXTURE_2D, GLuint(texture));
    gl.BindRenderbuffer(RenderbufferTarget, GLuint(renderbuffer));
    if (status != FramebufferComplete) {
        release();
        throw std::runtime_error("Scene framebuffer incomplete");
    }
    extent = size;
    ++generations;
    return true;
}
void RenderTarget::bind() const {
    gl.BindFramebuffer(DrawFramebuffer, framebuffer);
    glViewport(0, 0, GLsizei(extent.x), GLsizei(extent.y));
}
void RenderTarget::present(GLuint destination, PixelSize to) const {
    if (!framebuffer || to.empty())
        return;
    gl.BindFramebuffer(ReadFramebuffer, framebuffer);
    gl.BindFramebuffer(DrawFramebuffer, destination);
    bool same = to == extent;
    gl.BlitFramebuffer(0, 0, GLint(extent.x), GLint(extent.y), 0, 0, GLint(to.x), GLint(to.y),
                       GL_COLOR_BUFFER_BIT, same ? GL_NEAREST : GL_LINEAR);
    gl.BindFramebuffer(ReadFramebuffer, destination);
}
} // namespace starta
