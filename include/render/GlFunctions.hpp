#pragma once
#include <SFML/OpenGL.hpp>
#include <SFML/Window/Context.hpp>
#include <cstddef>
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
        if (!address) {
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
    STARTA_GL(void, EnableVertexAttribArray, GLuint);
    STARTA_GL(void, VertexAttribPointer, GLuint, GLint, GLenum, GLboolean, GLsizei, const void *);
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
#undef STARTA_GL
};
inline constexpr GLenum ArrayBuffer = 0x8892, StaticDraw = 0x88e4, DynamicDraw = 0x88e8;
} // namespace starta
