#pragma once
#include "render/GlFunctions.hpp"
#include "mesh/MarchingCubes.hpp"
namespace starta {
/// Owns one VAO/VBO pair. Destruction always occurs on the context thread.
class GpuMesh {
    GlFunctions &gl;
    GLuint vao{}, buffer{};
    GLsizei count{};

  public:
    explicit GpuMesh(GlFunctions &);
    ~GpuMesh();
    GpuMesh(const GpuMesh &) = delete;
    GpuMesh &operator=(const GpuMesh &) = delete;
    void upload(const Mesh &, GLenum usage = StaticDraw);
    void draw() const;
};
} // namespace starta
