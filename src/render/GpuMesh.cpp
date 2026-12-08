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
}
GpuMesh::~GpuMesh() {
    gl.DeleteBuffers(1, &buffer);
    gl.DeleteVertexArrays(1, &vao);
}
void GpuMesh::upload(const Mesh &m, GLenum usage) {
    gl.BindBuffer(ArrayBuffer, buffer);
    gl.BufferData(ArrayBuffer, m.size() * sizeof(Vertex), m.data(), usage);
    count = GLsizei(m.size());
}
void GpuMesh::draw() const {
    gl.BindVertexArray(vao);
    glDrawArrays(GL_TRIANGLES, 0, count);
}
} // namespace starta
