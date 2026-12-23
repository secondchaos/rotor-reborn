#pragma once
// 3D scene rendering: meshes, terrain, debug lines.
//
// World coordinates follow the original convention (+Y down, +Z forward).
// The camera converts them into OpenGL eye space with a 180 degree rotation
// around X ((x, y, z) -> (x, -y, -z)), which is a proper rotation, so the
// scene is not mirrored.
#include <memory>
#include <vector>

#include "assets/level_data.hpp"
#include "core/math.hpp"
#include "rendering/mesh_cache.hpp"
#include "rendering/shader.hpp"
#include "rendering/texture_cache.hpp"

namespace rcsc {

struct CameraView {
    Vec3 eye;
    Vec3 target;
    float rollRadians = 0;
    /// Distance of the projection plane for a 320 pixel wide screen
    /// (original "CAMERA_n_PERSPECT" setting, 512 by default).
    float projectionDistance = 512;
};

struct DebugLine {
    Vec3 a, b;
    Vec3 color;
};

class Renderer {
public:
    Renderer();
    ~Renderer();
    bool init(std::string& error);

    TextureCache& textures() { return textures_; }
    MeshCache& meshes() { return meshes_; }

    void beginFrame(int viewportWidth, int viewportHeight, const Vec3& clearColor);
    /// Retro mode: the 3D scene is rendered at the original 320 x 240 and
    /// scaled up without filtering in endFrame().
    void setRetroResolution(bool enabled) { retro_ = enabled; }
    /// Finishes the 3D part of the frame (blits the retro buffer).
    void endFrame();
    void setCamera(const CameraView& camera);
    const Mat4& viewProjection() const { return viewProjection_; }

    /// Draws one mesh with the given model matrix (world units).
    void drawMesh(const Mesh& mesh, const Mat4& model, float alpha = 1.0f);
    void drawEntity(const Entity& entity, const Mat4& model);
    /// Draws a mesh with its colors multiplied by `tint`.
    void drawMeshTinted(const Mesh& mesh, const Mat4& model, const Vec3& tint);
    /// Draws a mesh as a flat translucent silhouette (helicopter shadow).
    void drawSilhouette(const Mesh& mesh, const Mat4& model, const Vec3& color, float alpha);
    /// Draws an untextured, flat shaded shadow-like quad list etc.
    void drawVertices(const std::vector<GpuVertex>& triangles, GLuint texture, bool translucent);

    /// Builds (once per level) and draws the terrain height field.
    void setTerrain(const LevelData& level);
    void drawTerrain();

    void addDebugLine(const Vec3& a, const Vec3& b, const Vec3& color) { debugLines_.push_back({a, b, color}); }
    void addDebugBox(const Vec3& center, const Vec3& halfSize, const Vec3& color);
    void addDebugCircle(const Vec3& center, float radius, const Vec3& color);
    void flushDebugLines();

    /// Screen space projection of a world point (returns false if behind camera).
    bool projectToScreen(const Vec3& world, float& sx, float& sy) const;

    void clearLevelResources();

private:
    void drawBatches(const GpuMesh& mesh, const Mat4& model, float alpha);

    TextureCache textures_;
    MeshCache meshes_{textures_};
    ShaderProgram sceneShader_;
    ShaderProgram lineShader_;
    Mat4 view_, projection_, viewProjection_;
    int viewportWidth_ = 1, viewportHeight_ = 1;
    GpuMesh terrain_;
    std::vector<DebugLine> debugLines_;
    GLuint lineVao_ = 0, lineVbo_ = 0;
    GLuint dynamicVao_ = 0, dynamicVbo_ = 0;
    void ensureRetroTarget();
    bool retro_ = false;
    GLuint retroFbo_ = 0, retroColor_ = 0, retroDepth_ = 0;
    int windowWidth_ = 1, windowHeight_ = 1;
    Vec3 solidColor_;
    Vec3 tint_{1, 1, 1};
    float solidAlpha_ = 0;
};


} // namespace rcsc
