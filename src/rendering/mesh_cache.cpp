#include "rendering/mesh_cache.hpp"

#include <algorithm>
#include <cstddef>
#include <tuple>

namespace rcsc {

GpuMesh uploadVertices(const std::vector<GpuVertex>& vertices, std::vector<DrawBatch> batches) {
    GpuMesh gpu;
    gpu.batches = std::move(batches);
    glGenVertexArrays(1, &gpu.vao);
    glGenBuffers(1, &gpu.vbo);
    glBindVertexArray(gpu.vao);
    glBindBuffer(GL_ARRAY_BUFFER, gpu.vbo);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size() * sizeof(GpuVertex)), vertices.data(),
                 GL_STATIC_DRAW);
    auto attrib = [](GLuint index, GLint size, size_t offset) {
        glEnableVertexAttribArray(index);
        glVertexAttribPointer(index, size, GL_FLOAT, GL_FALSE, sizeof(GpuVertex),
                              reinterpret_cast<const void*>(offset));
    };
    attrib(0, 3, offsetof(GpuVertex, x));
    attrib(1, 2, offsetof(GpuVertex, u));
    attrib(2, 4, offsetof(GpuVertex, r));
    glBindVertexArray(0);
    return gpu;
}

void destroyMesh(GpuMesh& mesh) {
    if (mesh.vbo) glDeleteBuffers(1, &mesh.vbo);
    if (mesh.vao) glDeleteVertexArrays(1, &mesh.vao);
    mesh = {};
}

const GpuMesh& MeshCache::get(const Mesh& mesh) {
    auto it = meshes_.find(&mesh);
    if (it != meshes_.end()) return it->second;

    // Sort faces by (translucent, texture) so that each combination is one batch.
    struct FaceRef {
        GLuint texture;
        BlendValue blend;
        const MeshFace* face;
    };
    std::vector<FaceRef> refs;
    refs.reserve(mesh.faces.size());
    for (const auto& f : mesh.faces) {
        GLuint tex = textures_.white();
        if (!f.texture.empty())
            if (const GpuTexture* t = textures_.find(f.texture)) tex = t->id;
        refs.push_back({tex, f.blend, &f});
    }
    // Opaque faces first, then the blended ones.
    std::stable_sort(refs.begin(), refs.end(), [](const FaceRef& a, const FaceRef& b) {
        return std::tie(a.blend, a.texture) < std::tie(b.blend, b.texture);
    });

    std::vector<GpuVertex> vertices;
    std::vector<DrawBatch> batches;
    vertices.reserve(refs.size() * 3);
    for (const auto& ref : refs) {
        if (batches.empty() || batches.back().texture != ref.texture || batches.back().blend != ref.blend)
            batches.push_back({ref.texture, static_cast<GLint>(vertices.size()), 0, ref.blend});
        const MeshFace& f = *ref.face;
        for (int k = 0; k < 3; ++k) {
            int vi = f.vertex[static_cast<size_t>(k)];
            const Vec3& p = mesh.vertices[static_cast<size_t>(vi)];
            Vec2 uv = static_cast<size_t>(vi) < mesh.uvs.size() ? mesh.uvs[static_cast<size_t>(vi)] : Vec2{};
            const auto& c = f.gouraud ? f.vertexColor[static_cast<size_t>(k)] : f.flatColor;
            vertices.push_back({p.x, p.y, p.z, uv.x, uv.y, c[0] / 128.0f, c[1] / 128.0f, c[2] / 128.0f, 1.0f});
        }
        batches.back().count += 3;
    }
    return meshes_[&mesh] = uploadVertices(vertices, std::move(batches));
}

void MeshCache::clear() {
    for (auto& [key, gpu] : meshes_) destroyMesh(gpu);
    meshes_.clear();
}

} // namespace rcsc
