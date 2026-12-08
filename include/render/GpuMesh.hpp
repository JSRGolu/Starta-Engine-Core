#pragma once
#include "mesh/MarchingCubes.hpp"
#include "render/GlFunctions.hpp"
#include <span>
namespace starta {
/// Owns one VAO/VBO pair plus an optional attribute-3 UV buffer. Destruction always occurs on
/// the context thread. Vertex layout (9 floats) stays unchanged for bit-exact mesh determinism.
class GpuMesh {
    GlFunctions &gl;
    GLuint vao{}, buffer{}, uvBuffer{};
    GLsizei count{};
    bool uvEnabled = false;

  public:
    explicit GpuMesh(GlFunctions &);
    ~GpuMesh();
    GpuMesh(const GpuMesh &) = delete;
    GpuMesh &operator=(const GpuMesh &) = delete;
    void upload(const Mesh &, GLenum usage = StaticDraw);
    /// Uploads vertices together with explicit per-vertex (u, v) coordinates (2 floats per vertex).
    void upload(const Mesh &, std::span<const float> uvs, GLenum usage = StaticDraw);
    bool hasUvs() const { return uvEnabled; }
    void draw() const;
};
} // namespace starta
