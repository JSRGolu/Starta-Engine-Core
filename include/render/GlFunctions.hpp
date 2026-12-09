#pragma once
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#endif
#include <SFML/OpenGL.hpp>
#include <SFML/Window/Context.hpp>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#ifndef APIENTRY
#define APIENTRY
#endif
namespace starta {
/// The SFML context owns the procedure addresses. Construct after making it current.
class GlFunctions {
    template <class T> static T load(const char *name) {
        auto address = sf::Context::getFunction(name);
        auto bits = reinterpret_cast<std::uintptr_t>(address);
        if (!address || bits == 1 || bits == 2 || bits == 3 ||
            bits == ~static_cast<std::uintptr_t>(0)) {
            throw std::runtime_error(std::string("Missing OpenGL procedure: ") + name);
        }
        return reinterpret_cast<T>(address);
    }

  public:
#define STARTA_GL(result, name, ...)                                                               \
    using name##Proc = result(APIENTRY *)(__VA_ARGS__);                                            \
    name##Proc name = load<name##Proc>("gl" #name)
    STARTA_GL(void, GenFramebuffers, GLsizei, GLuint *);
    STARTA_GL(void, DeleteFramebuffers, GLsizei, const GLuint *);
    STARTA_GL(void, BindFramebuffer, GLenum, GLuint);
    STARTA_GL(void, FramebufferTexture2D, GLenum, GLenum, GLenum, GLuint, GLint);
    STARTA_GL(GLenum, CheckFramebufferStatus, GLenum);
    STARTA_GL(void, ActiveTexture, GLenum);
    STARTA_GL(void, Uniform1i, GLint, GLint);
    STARTA_GL(void, GenVertexArrays, GLsizei, GLuint *);
    STARTA_GL(void, DeleteVertexArrays, GLsizei, const GLuint *);
    STARTA_GL(void, BindVertexArray, GLuint);
    STARTA_GL(void, GenBuffers, GLsizei, GLuint *);
    STARTA_GL(void, DeleteBuffers, GLsizei, const GLuint *);
    STARTA_GL(void, BindBuffer, GLenum, GLuint);
    STARTA_GL(void, BufferData, GLenum, std::ptrdiff_t, const void *, GLenum);
    STARTA_GL(void, BufferSubData, GLenum, std::ptrdiff_t, std::ptrdiff_t, const void *);
    STARTA_GL(void, EnableVertexAttribArray, GLuint);
    STARTA_GL(void, VertexAttribPointer, GLuint, GLint, GLenum, GLboolean, GLsizei, const void *);
    STARTA_GL(void, VertexAttribDivisor, GLuint, GLuint);
    STARTA_GL(void, DrawArraysInstanced, GLenum, GLint, GLsizei, GLsizei);
    STARTA_GL(void, DrawElementsInstanced, GLenum, GLsizei, GLenum, const void *, GLsizei);
    STARTA_GL(GLuint, GetUniformBlockIndex, GLuint, const char *);
    STARTA_GL(void, UniformBlockBinding, GLuint, GLuint, GLuint);
    STARTA_GL(void, BindBufferBase, GLenum, GLuint, GLuint);
    STARTA_GL(GLuint, CreateShader, GLenum);
    STARTA_GL(void, ShaderSource, GLuint, GLsizei, const char *const *, const GLint *);
    STARTA_GL(void, CompileShader, GLuint);
    STARTA_GL(void, GetShaderiv, GLuint, GLenum, GLint *);
    STARTA_GL(void, GetShaderInfoLog, GLuint, GLsizei, GLsizei *, char *);
    STARTA_GL(void, DeleteShader, GLuint);
    STARTA_GL(GLuint, CreateProgram, void);
    STARTA_GL(void, AttachShader, GLuint, GLuint);
    STARTA_GL(void, LinkProgram, GLuint);
    STARTA_GL(void, GetProgramiv, GLuint, GLenum, GLint *);
    STARTA_GL(void, GetProgramInfoLog, GLuint, GLsizei, GLsizei *, char *);
    STARTA_GL(void, DeleteProgram, GLuint);
    STARTA_GL(void, UseProgram, GLuint);
    STARTA_GL(GLint, GetUniformLocation, GLuint, const char *);
    STARTA_GL(void, Uniform3f, GLint, GLfloat, GLfloat, GLfloat);
    STARTA_GL(void, Uniform1f, GLint, GLfloat);
    STARTA_GL(void, Uniform2f, GLint, GLfloat, GLfloat);
    STARTA_GL(void, Uniform4f, GLint, GLfloat, GLfloat, GLfloat, GLfloat);
    STARTA_GL(void, DisableVertexAttribArray, GLuint);
    STARTA_GL(void, VertexAttrib2f, GLuint, GLfloat, GLfloat);
    STARTA_GL(void, GenerateMipmap, GLenum);
    STARTA_GL(const GLubyte *, GetStringi, GLenum, GLuint);
    // Off-screen scene targets and GPU timing (core in OpenGL 3.3).
    STARTA_GL(void, GenRenderbuffers, GLsizei, GLuint *);
    STARTA_GL(void, DeleteRenderbuffers, GLsizei, const GLuint *);
    STARTA_GL(void, BindRenderbuffer, GLenum, GLuint);
    STARTA_GL(void, RenderbufferStorage, GLenum, GLenum, GLsizei, GLsizei);
    STARTA_GL(void, RenderbufferStorageMultisample, GLenum, GLsizei, GLenum, GLsizei, GLsizei);
    STARTA_GL(void, FramebufferRenderbuffer, GLenum, GLenum, GLenum, GLuint);
    STARTA_GL(void, BlitFramebuffer, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint,
              GLbitfield, GLenum);
    STARTA_GL(void, GenQueries, GLsizei, GLuint *);
    STARTA_GL(void, DeleteQueries, GLsizei, const GLuint *);
    STARTA_GL(void, BeginQuery, GLenum, GLuint);
    STARTA_GL(void, EndQuery, GLenum);
    STARTA_GL(void, GetQueryObjectui64v, GLuint, GLenum, std::uint64_t *);
#undef STARTA_GL
};
inline constexpr GLenum ArrayBuffer = 0x8892, ElementArrayBuffer = 0x8893,
                        UniformBuffer = 0x8A11, StreamDraw = 0x88E0, StaticDraw = 0x88e4,
                        DynamicDraw = 0x88e8;
inline constexpr GLuint InvalidUniformBlock = 0xFFFFFFFFu;
inline constexpr GLenum FramebufferTarget = 0x8D40, ReadFramebuffer = 0x8CA8,
                        DrawFramebuffer = 0x8CA9, DrawFramebufferBinding = 0x8CA6,
                        ReadFramebufferBinding = 0x8CAA, RenderbufferTarget = 0x8D41,
                        RenderbufferBinding = 0x8CA7, ColorAttachment0 = 0x8CE0,
                        DepthAttachment = 0x8D00, FramebufferComplete = 0x8CD5,
                        DepthComponent24 = 0x81A6, Rgba16F = 0x881A, Rg16F = 0x822F, Rg = 0x8227,
                        HalfFloat = 0x140B,
                        Srgb8Alpha8 = 0x8C43, R8 = 0x8229,
                        MaxSamples = 0x8D57, ClampToEdge = 0x812F, Texture0 = 0x84C0,
                        TextureCubeMap = 0x8513, TextureCubeMapPositiveX = 0x8515,
                        TextureCubeMapSeamless = 0x884F, ClipDistance0 = 0x3000,
                        NumExtensions = 0x821D, TextureMaxAnisotropyExt = 0x84FE,
                        MaxTextureMaxAnisotropyExt = 0x84FF, TimeElapsed = 0x88BF,
                        QueryResult = 0x8866, QueryResultAvailable = 0x8867;
} // namespace starta
