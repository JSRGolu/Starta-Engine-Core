#include "render/GpuMesh.hpp"
#include <cmath>
#include <cstring>
#include <unordered_map>
#include <vector>
namespace starta {
namespace {
struct VertexKey {
    Vertex v;
    bool operator==(const VertexKey &o) const {
        return std::memcmp(&v, &o.v, sizeof(Vertex)) == 0;
    }
};
struct VertexKeyHash {
    std::size_t operator()(const VertexKey &k) const noexcept {
        std::uint32_t words[9];
        std::memcpy(words, &k.v, sizeof(words));
        std::size_t h = 0x9e3779b97f4a7c15ull;
        for (auto w : words)
            h ^= std::size_t(w) + 0x9e3779b9u + (h << 6) + (h >> 2);
        return h;
    }
};
} // namespace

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
    if (indexBuffer)
        gl.DeleteBuffers(1, &indexBuffer);
    if (uvBuffer)
        gl.DeleteBuffers(1, &uvBuffer);
    gl.DeleteBuffers(1, &buffer);
    gl.DeleteVertexArrays(1, &vao);
}
void GpuMesh::computeBounds(const Mesh &m) {
    float maxSq = 0.f;
    for (const auto &v : m) {
        float d2 = v.x * v.x + v.y * v.y + v.z * v.z;
        if (d2 > maxSq)
            maxSq = d2;
    }
    localRadius = maxSq > 0.f ? std::sqrt(maxSq) : 1.f;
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
    indexCount = 0;
    count = GLsizei(m.size());
    computeBounds(m);
}
void GpuMesh::uploadWelded(const Mesh &m, GLenum usage) {
    if (m.empty()) {
        upload(m, usage);
        return;
    }
    std::vector<Vertex> unique;
    unique.reserve(m.size() / 2 + 16);
    std::vector<std::uint32_t> indices;
    indices.reserve(m.size());
    std::unordered_map<VertexKey, std::uint32_t, VertexKeyHash> table;
    table.reserve(m.size());
    for (const auto &v : m) {
        auto [it, inserted] = table.emplace(VertexKey{v}, std::uint32_t(unique.size()));
        if (inserted)
            unique.push_back(v);
        indices.push_back(it->second);
    }
    // Only allocate an EBO when welding actually reduces vertex count meaningfully.
    if (unique.size() * 10 >= m.size() * 9) {
        upload(m, usage);
        return;
    }
    gl.BindVertexArray(vao);
    gl.BindBuffer(ArrayBuffer, buffer);
    gl.BufferData(ArrayBuffer, unique.size() * sizeof(Vertex), unique.data(), usage);
    if (!indexBuffer)
        gl.GenBuffers(1, &indexBuffer);
    gl.BindBuffer(ElementArrayBuffer, indexBuffer);
    gl.BufferData(ElementArrayBuffer, indices.size() * sizeof(std::uint32_t), indices.data(),
                  usage);
    if (uvEnabled) {
        gl.DisableVertexAttribArray(3);
        gl.VertexAttrib2f(3, 0.f, 0.f);
        uvEnabled = false;
    }
    count = GLsizei(unique.size());
    indexCount = GLsizei(indices.size());
    computeBounds(unique);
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
void GpuMesh::bindInstanceRange(GLuint instanceVbo, std::size_t byteOffset, GLsizei stride) {
    if (boundInstanceVbo == instanceVbo && boundInstanceOffset == byteOffset && instanceVbo != 0)
        return;
    gl.BindVertexArray(vao);
    gl.BindBuffer(ArrayBuffer, instanceVbo);
    const bool firstBind = boundInstanceVbo != instanceVbo;
    for (unsigned i = 0; i < 5; ++i) {
        GLuint loc = 4 + i;
        if (firstBind) {
            gl.EnableVertexAttribArray(loc);
            gl.VertexAttribDivisor(loc, 1);
        }
        gl.VertexAttribPointer(
            loc, 4, GL_FLOAT, GL_FALSE, stride,
            reinterpret_cast<const void *>(byteOffset + std::size_t(i) * 4 * sizeof(float)));
    }
    boundInstanceVbo = instanceVbo;
    boundInstanceOffset = byteOffset;
}
void GpuMesh::draw() const {
    gl.BindVertexArray(vao);
    if (indexCount > 0)
        glDrawElements(GL_TRIANGLES, indexCount, GL_UNSIGNED_INT, nullptr);
    else
        glDrawArrays(GL_TRIANGLES, 0, count);
}
void GpuMesh::drawInstanced(GLsizei instances) const {
    if (instances <= 0)
        return;
    gl.BindVertexArray(vao);
    if (indexCount > 0)
        gl.DrawElementsInstanced(GL_TRIANGLES, indexCount, GL_UNSIGNED_INT, nullptr, instances);
    else
        gl.DrawArraysInstanced(GL_TRIANGLES, 0, count, instances);
}
} // namespace starta
