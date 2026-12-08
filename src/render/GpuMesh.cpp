#include "render/GpuMesh.hpp"
namespace starta {
GpuMesh::GpuMesh(GlFunctions &api) : gl(api) {
    gl.GenVertexArrays(1, &vao);
    gl.GenBuffers(1, &buffer);
    gl.BindVertexArray(vao);
    gl.BindBuffer(ArrayBuffer, buffer);
    for (unsigned i = 0; i < 3; ++i) {
        gl.EnableVertexAttribArray(i);
        gl.VertexAttribPointer(i, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                               reinterpret_cast<const void *>(i * 3 * sizeof(float)));
    }
    gl.DisableVertexAttribArray(3);
    gl.VertexAttrib2f(3, 0.f, 0.f);
}
GpuMesh::~GpuMesh() {
    if (uvBuffer)
        gl.DeleteBuffers(1, &uvBuffer);
    gl.DeleteBuffers(1, &buffer);
    gl.DeleteVertexArrays(1, &vao);
}
void GpuMesh::upload(const Mesh &m, GLenum usage) {
    gl.BindVertexArray(vao);
    gl.BindBuffer(ArrayBuffer, buffer);
    gl.BufferData(ArrayBuffer, m.size() * sizeof(Vertex), m.data(), usage);
    if (uvEnabled) {
        gl.DisableVertexAttribArray(3);
        gl.VertexAttrib2f(3, 0.f, 0.f);
        uvEnabled = false;
    }
    count = GLsizei(m.size());
}
void GpuMesh::upload(const Mesh &m, std::span<const float> uvs, GLenum usage) {
    upload(m, usage);
    if (uvs.size() != m.size() * 2)
        return;
    if (!uvBuffer)
        gl.GenBuffers(1, &uvBuffer);
    gl.BindVertexArray(vao);
    gl.BindBuffer(ArrayBuffer, uvBuffer);
    gl.BufferData(ArrayBuffer, uvs.size() * sizeof(float), uvs.data(), usage);
    gl.EnableVertexAttribArray(3);
    gl.VertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);
    uvEnabled = true;
}
void GpuMesh::draw() const {
    gl.BindVertexArray(vao);
    glDrawArrays(GL_TRIANGLES, 0, count);
}
} // namespace starta
