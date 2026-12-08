#include "render/ShadowMap.hpp"
namespace starta {
namespace {
constexpr GLenum framebufferTarget=0x8D40, depthAttachment=0x8D00, complete=0x8CD5;
constexpr GLenum drawTarget=0x8CA9, readTarget=0x8CA8, texture0=0x84C0;
}
ShadowMap::ShadowMap(GlFunctions &api):gl(api) {
    GLint draw,read,bound;
    glGetIntegerv(0x8CA6,&draw);
    glGetIntegerv(0x8CAA,&read);
    glGetIntegerv(GL_TEXTURE_BINDING_2D,&bound);
    glGenTextures(1,&texture);
    glBindTexture(GL_TEXTURE_2D,texture);
    glTexImage2D(GL_TEXTURE_2D,0,0x81A6,resolution,resolution,0,GL_DEPTH_COMPONENT,GL_UNSIGNED_INT,nullptr);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,0x812F);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,0x812F);
    gl.GenFramebuffers(1,&framebuffer);
    gl.BindFramebuffer(framebufferTarget,framebuffer);
    gl.FramebufferTexture2D(framebufferTarget,depthAttachment,GL_TEXTURE_2D,texture,0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    auto status=gl.CheckFramebufferStatus(framebufferTarget);
    gl.BindFramebuffer(drawTarget,draw);
    gl.BindFramebuffer(readTarget,read);
    glBindTexture(GL_TEXTURE_2D,bound);
    if(status!=complete) {
        gl.DeleteFramebuffers(1,&framebuffer);
        glDeleteTextures(1,&texture);
        throw std::runtime_error("Sun depth framebuffer incomplete");
    }
}
ShadowMap::~ShadowMap() {
    gl.DeleteFramebuffers(1,&framebuffer);
    glDeleteTextures(1,&texture);
}
void ShadowMap::begin() const {
    gl.BindFramebuffer(drawTarget,framebuffer);
    glViewport(0,0,resolution,resolution);
    glClear(GL_DEPTH_BUFFER_BIT);
}
void ShadowMap::sample() const {
    gl.ActiveTexture(texture0);
    glBindTexture(GL_TEXTURE_2D,texture);
}
}
