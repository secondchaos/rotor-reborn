#pragma once
// Converts decoded meshes into OpenGL vertex buffers (one draw batch per
// texture and blend mode).
#include <map>
#include <vector>

#include "assets/model.hpp"
#include "rendering/gl.hpp"
#include "rendering/texture_cache.hpp"

namespace rcsc {

/// Interleaved vertex as sent to the GPU.
struct GpuVertex {
    float x, y, z;
    float u, v;
    float r, g, b, a; ///< vertex color, 1.0 = neutral (original value 128)
};

struct DrawBatch {
    GLuint texture = 0;
    GLint first = 0;
    GLsizei count = 0;
    BlendValue blend = 0; ///< see MeshFace::blend
};

struct GpuMesh {
    GLuint vao = 0;
    GLuint vbo = 0;
    std::vector<DrawBatch> batches;
};

/// Uploads vertices into a new VAO/VBO using the GpuVertex layout.
GpuMesh uploadVertices(const std::vector<GpuVertex>& vertices, std::vector<DrawBatch> batches);
void destroyMesh(GpuMesh& mesh);

class MeshCache {
public:
    explicit MeshCache(TextureCache& textures) : textures_(textures) {}
    MeshCache(const MeshCache&) = delete;
    MeshCache& operator=(const MeshCache&) = delete;
    ~MeshCache() { clear(); }

    /// Returns the GPU version of `mesh`, uploading it on first use. The mesh
    /// must outlive the cache entry (meshes are owned by LevelData).
    const GpuMesh& get(const Mesh& mesh);
    void clear();

private:
    TextureCache& textures_;
    std::map<const Mesh*, GpuMesh> meshes_;
};

} // namespace rcsc
