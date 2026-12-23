#include "rendering/renderer.hpp"

#include <cmath>
#include <cstddef>

namespace rcsc {
namespace {

const char* kSceneVertexShader = R"(#version 330 core
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec2 aTexCoord;
layout(location = 2) in vec4 aColor;
uniform mat4 uViewProjection;
uniform mat4 uModel;
out vec2 vTexCoord;
out vec4 vColor;
void main() {
    vTexCoord = aTexCoord;
    vColor = aColor;
    gl_Position = uViewProjection * uModel * vec4(aPosition, 1.0);
}
)";

// Texture * vertex color like the PSX GPU ("128 = 1.0" modulation), with the
// hardware's rule that texel 0x0000 is transparent.
const char* kSceneFragmentShader = R"(#version 330 core
in vec2 vTexCoord;
in vec4 vColor;
uniform sampler2D uTexture;
uniform float uAlpha;
uniform float uColorScale; // additive faces: intensity of the added color
uniform vec3 uTint;        // color multiplier for highlighting objects
uniform vec4 uSolidColor; // a > 0: draw the silhouette in this color (shadows)
out vec4 fragColor;
void main() {
    vec4 texel = texture(uTexture, vTexCoord);
    if (texel.a < 0.5) discard;
    if (uSolidColor.a > 0.0) {
        fragColor = uSolidColor;
        return;
    }
    vec3 color = min(texel.rgb * vColor.rgb, vec3(1.0)) * uColorScale * uTint;
    fragColor = vec4(color, uAlpha * vColor.a);
}
)";

const char* kLineVertexShader = R"(#version 330 core
layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aColor;
uniform mat4 uViewProjection;
out vec3 vColor;
void main() {
    vColor = aColor;
    gl_Position = uViewProjection * vec4(aPosition, 1.0);
}
)";

const char* kLineFragmentShader = R"(#version 330 core
in vec3 vColor;
out vec4 fragColor;
void main() { fragColor = vec4(vColor, 1.0); }
)";

constexpr BlendValue kBlendSubtractive = 2;
constexpr int kRetroWidth = 320, kRetroHeight = 240;

/// World (Y down, Z forward) to OpenGL world (Y up, Z backward).
Vec3 toGl(const Vec3& v) { return {v.x, -v.y, -v.z}; }

} // namespace

Renderer::Renderer() = default;

Renderer::~Renderer() {
    clearLevelResources();
    if (retroFbo_) glDeleteFramebuffers(1, &retroFbo_);
    if (retroColor_) glDeleteTextures(1, &retroColor_);
    if (retroDepth_) glDeleteRenderbuffers(1, &retroDepth_);
    if (lineVbo_) glDeleteBuffers(1, &lineVbo_);
    if (lineVao_) glDeleteVertexArrays(1, &lineVao_);
    if (dynamicVbo_) glDeleteBuffers(1, &dynamicVbo_);
    if (dynamicVao_) glDeleteVertexArrays(1, &dynamicVao_);
}

bool Renderer::init(std::string& error) {
    if (!sceneShader_.build(kSceneVertexShader, kSceneFragmentShader, error)) return false;
    if (!lineShader_.build(kLineVertexShader, kLineFragmentShader, error)) return false;

    glGenVertexArrays(1, &lineVao_);
    glGenBuffers(1, &lineVbo_);
    glBindVertexArray(lineVao_);
    glBindBuffer(GL_ARRAY_BUFFER, lineVbo_);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), reinterpret_cast<const void*>(3 * sizeof(float)));

    glGenVertexArrays(1, &dynamicVao_);
    glGenBuffers(1, &dynamicVbo_);
    glBindVertexArray(dynamicVao_);
    glBindBuffer(GL_ARRAY_BUFFER, dynamicVbo_);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(GpuVertex), reinterpret_cast<const void*>(offsetof(GpuVertex, x)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(GpuVertex), reinterpret_cast<const void*>(offsetof(GpuVertex, u)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(GpuVertex), reinterpret_cast<const void*>(offsetof(GpuVertex, r)));
    glBindVertexArray(0);
    return gl::checkErrors("Renderer::init");
}

void Renderer::ensureRetroTarget() {
    if (retroFbo_) return;
    glGenFramebuffers(1, &retroFbo_);
    glGenTextures(1, &retroColor_);
    glBindTexture(GL_TEXTURE_2D, retroColor_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kRetroWidth, kRetroHeight, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glGenRenderbuffers(1, &retroDepth_);
    glBindRenderbuffer(GL_RENDERBUFFER, retroDepth_);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, kRetroWidth, kRetroHeight);
    glBindFramebuffer(GL_FRAMEBUFFER, retroFbo_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, retroColor_, 0);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, retroDepth_);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Renderer::endFrame() {
    if (!retro_) return;
    // Scale the 4:3 low resolution image into the window, centred.
    glBindFramebuffer(GL_READ_FRAMEBUFFER, retroFbo_);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glViewport(0, 0, windowWidth_, windowHeight_);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    int w = windowWidth_, h = windowWidth_ * 3 / 4;
    if (h > windowHeight_) {
        h = windowHeight_;
        w = windowHeight_ * 4 / 3;
    }
    int x = (windowWidth_ - w) / 2, y = (windowHeight_ - h) / 2;
    glBlitFramebuffer(0, 0, kRetroWidth, kRetroHeight, x, y, x + w, y + h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Renderer::beginFrame(int width, int height, const Vec3& clearColor) {
    windowWidth_ = std::max(width, 1);
    windowHeight_ = std::max(height, 1);
    if (retro_) {
        ensureRetroTarget();
        glBindFramebuffer(GL_FRAMEBUFFER, retroFbo_);
        width = kRetroWidth;
        height = kRetroHeight;
    } else {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
    viewportWidth_ = std::max(width, 1);
    viewportHeight_ = std::max(height, 1);
    glViewport(0, 0, viewportWidth_, viewportHeight_);
    glClearColor(clearColor.x, clearColor.y, clearColor.z, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDisable(GL_CULL_FACE); // original meshes are drawn double sided
}

void Renderer::setCamera(const CameraView& camera) {
    // The original projects onto a 320 x 240 screen at distance H.
    float fovY = 2.0f * std::atan(120.0f / camera.projectionDistance);
    float aspect = static_cast<float>(viewportWidth_) / static_cast<float>(viewportHeight_);
    // Keep the original horizontal field of view on wide screens? No: keep the
    // vertical one and show more to the sides (like most remasters).
    projection_ = Mat4::perspective(fovY, aspect, 8.0f, 60000.0f);

    Vec3 eye = toGl(camera.eye), target = toGl(camera.target);
    Vec3 forward = normalize(target - eye);
    Vec3 up{0, 1, 0};
    if (std::fabs(dot(forward, up)) > 0.999f) up = {0, 0, 1};
    if (camera.rollRadians != 0) up = Mat3::axisAngle(forward, camera.rollRadians) * up;
    Mat4 flip = Mat4::scale({1, -1, -1});
    view_ = Mat4::lookAt(eye, target, up) * flip;
    viewProjection_ = projection_ * view_;
}

void Renderer::drawBatches(const GpuMesh& mesh, const Mat4& model, float alpha) {
    sceneShader_.use();
    sceneShader_.set("uSolidColor", solidColor_.x, solidColor_.y, solidColor_.z, solidAlpha_);
    sceneShader_.set("uTint", tint_);
    sceneShader_.set("uViewProjection", viewProjection_);
    sceneShader_.set("uModel", model);
    sceneShader_.set("uTexture", 0);
    glActiveTexture(GL_TEXTURE0);
    glBindVertexArray(mesh.vao);
    for (const auto& batch : mesh.batches) {
        bool subtractive = batch.blend == kBlendSubtractive && solidAlpha_ <= 0;
        bool additive = batch.blend != 0 && !subtractive && solidAlpha_ <= 0;
        bool blend = subtractive || additive || alpha < 0.999f || solidAlpha_ > 0;
        float colorScale = 1.0f;
        if (blend) {
            glEnable(GL_BLEND);
            glDepthMask(GL_FALSE);
            if (subtractive) {
                // PSX mode "B - F": screen minus texture (shadows).
                glBlendEquation(GL_FUNC_REVERSE_SUBTRACT);
                glBlendFunc(GL_ONE, GL_ONE);
            } else if (additive) {
                // PSX mode "B + F" (rotor discs, water, mist, glow); the value
                // scales the added color (127 = 1.0).
                glBlendFunc(GL_ONE, GL_ONE);
                colorScale = static_cast<float>(batch.blend) / 127.0f * alpha;
            } else {
                glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            }
        }
        sceneShader_.set("uColorScale", colorScale);
        sceneShader_.set("uAlpha", alpha);
        glBindTexture(GL_TEXTURE_2D, batch.texture);
        glDrawArrays(GL_TRIANGLES, batch.first, batch.count);
        if (blend) {
            glBlendEquation(GL_FUNC_ADD);
            glDisable(GL_BLEND);
            glDepthMask(GL_TRUE);
        }
    }
    glBindVertexArray(0);
}

void Renderer::drawMesh(const Mesh& mesh, const Mat4& model, float alpha) {
    drawBatches(meshes_.get(mesh), model, alpha);
}

void Renderer::drawMeshTinted(const Mesh& mesh, const Mat4& model, const Vec3& tint) {
    tint_ = tint;
    drawBatches(meshes_.get(mesh), model, 1.0f);
    tint_ = {1, 1, 1};
}

void Renderer::drawSilhouette(const Mesh& mesh, const Mat4& model, const Vec3& color, float alpha) {
    solidColor_ = color;
    solidAlpha_ = alpha;
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    // Stencil-free trick against double blending of overlapping triangles:
    // draw with depth test "less" on a flattened mesh at a constant height.
    drawBatches(meshes_.get(mesh), model, 1.0f);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    solidAlpha_ = 0;
}

void Renderer::drawEntity(const Entity& entity, const Mat4& model) {
    for (const auto& mesh : entity.meshes) drawMesh(mesh, model);
}

void Renderer::drawVertices(const std::vector<GpuVertex>& triangles, GLuint texture, bool translucent) {
    if (triangles.empty()) return;
    glBindBuffer(GL_ARRAY_BUFFER, dynamicVbo_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(triangles.size() * sizeof(GpuVertex)), triangles.data(),
                 GL_STREAM_DRAW);
    GpuMesh temp;
    temp.vao = dynamicVao_;
    temp.batches.push_back({texture, 0, static_cast<GLsizei>(triangles.size()), translucent ? 127 : 0});
    drawBatches(temp, Mat4::identity(), 1.0f);
}

void Renderer::setTerrain(const LevelData& level) {
    destroyMesh(terrain_);
    auto floorEntity = level.entities.find("ENT_FLOOR_TEST");
    if (floorEntity == level.entities.end() || floorEntity->second.meshes.empty()) return;
    const Mesh& tileMesh = floorEntity->second.meshes.front();
    const HeightField& field = level.heightField;
    float span = tileMesh.boundsMax.x - tileMesh.boundsMin.x;
    if (span <= 0) return;

    std::vector<GpuVertex> vertices;
    std::vector<DrawBatch> batches;
    // Group faces by texture over all tiles.
    std::map<GLuint, std::vector<GpuVertex>> byTexture;
    for (const auto& placement : level.objects) {
        if (placement.entityName != "ENT_FLOOR_TEST") continue;
        // A tile covers 4096 x 4096 units (8 x 8 terrain cells).
        float originX = placement.position.x - 2048.0f;
        float originZ = placement.position.z - 2048.0f;
        int tileX = static_cast<int>(std::floor((originX + 8192.0f) / 4096.0f));
        int tileZ = static_cast<int>(std::floor((originZ + 8192.0f) / 4096.0f));
        int tileIndex = tileZ * 4 + tileX;
        for (const auto& face : tileMesh.faces) {
            GLuint tex = textures_.white();
            if (const GpuTexture* t = textures_.find(face.texture)) tex = t->id;
            auto& out = byTexture[tex];
            for (int k = 0; k < 3; ++k) {
                int vi = face.vertex[static_cast<size_t>(k)];
                const Vec3& p = tileMesh.vertices[static_cast<size_t>(vi)];
                int gx = static_cast<int>(std::lround((p.x - tileMesh.boundsMin.x) / span * 8.0f));
                int gz = static_cast<int>(std::lround((p.z - tileMesh.boundsMin.z) / span * 8.0f));
                float wx = originX + static_cast<float>(gx) * 512.0f;
                float wz = originZ + static_cast<float>(gz) * 512.0f;
                float wy = field.heightAt(wx, wz);
                Vec3 color{1, 1, 1};
                size_t ci = static_cast<size_t>(tileIndex * 81 + gz * 9 + gx);
                if (tileIndex >= 0 && ci < level.colorMap.size()) {
                    std::uint32_t c = level.colorMap[ci];
                    color = {static_cast<float>(c & 0xFF) / 128.0f, static_cast<float>((c >> 8) & 0xFF) / 128.0f,
                             static_cast<float>((c >> 16) & 0xFF) / 128.0f};
                }
                Vec2 uv = tileMesh.uvs[static_cast<size_t>(vi)];
                out.push_back({wx, wy, wz, uv.x, uv.y, color.x, color.y, color.z, 1.0f});
            }
        }
    }
    for (auto& [tex, list] : byTexture) {
        batches.push_back({tex, static_cast<GLint>(vertices.size()), static_cast<GLsizei>(list.size()), 0});
        vertices.insert(vertices.end(), list.begin(), list.end());
    }
    if (!vertices.empty()) terrain_ = uploadVertices(vertices, std::move(batches));
}

void Renderer::drawTerrain() {
    if (!terrain_.vao) return;
    // Objects lying flat on the ground (pads, shadows) share the floor plane;
    // the PSX sorted them by draw order, here the terrain is pushed back.
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(2.0f, 4.0f);
    drawBatches(terrain_, Mat4::identity(), 1.0f);
    glDisable(GL_POLYGON_OFFSET_FILL);
}

void Renderer::addDebugBox(const Vec3& c, const Vec3& h, const Vec3& color) {
    Vec3 p[8];
    for (int i = 0; i < 8; ++i)
        p[i] = {c.x + ((i & 1) ? h.x : -h.x), c.y + ((i & 2) ? h.y : -h.y), c.z + ((i & 4) ? h.z : -h.z)};
    const int edges[12][2] = {{0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3}, {4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
    for (const auto& e : edges) addDebugLine(p[e[0]], p[e[1]], color);
}

void Renderer::addDebugCircle(const Vec3& center, float radius, const Vec3& color) {
    constexpr int kSegments = 32;
    for (int i = 0; i < kSegments; ++i) {
        float a0 = kTwoPi * static_cast<float>(i) / kSegments, a1 = kTwoPi * static_cast<float>(i + 1) / kSegments;
        addDebugLine(center + Vec3{std::cos(a0) * radius, 0, std::sin(a0) * radius},
                     center + Vec3{std::cos(a1) * radius, 0, std::sin(a1) * radius}, color);
    }
}

void Renderer::flushDebugLines() {
    if (debugLines_.empty()) return;
    std::vector<float> data;
    data.reserve(debugLines_.size() * 12);
    for (const auto& l : debugLines_)
        for (const Vec3* p : {&l.a, &l.b}) data.insert(data.end(), {p->x, p->y, p->z, l.color.x, l.color.y, l.color.z});
    glDisable(GL_DEPTH_TEST);
    lineShader_.use();
    lineShader_.set("uViewProjection", viewProjection_);
    glBindVertexArray(lineVao_);
    glBindBuffer(GL_ARRAY_BUFFER, lineVbo_);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(data.size() * sizeof(float)), data.data(), GL_STREAM_DRAW);
    glDrawArrays(GL_LINES, 0, static_cast<GLsizei>(debugLines_.size() * 2));
    glBindVertexArray(0);
    glEnable(GL_DEPTH_TEST);
    debugLines_.clear();
}

bool Renderer::projectToScreen(const Vec3& world, float& sx, float& sy) const {
    const Mat4& m = viewProjection_;
    float x = m.at(0, 0) * world.x + m.at(0, 1) * world.y + m.at(0, 2) * world.z + m.at(0, 3);
    float y = m.at(1, 0) * world.x + m.at(1, 1) * world.y + m.at(1, 2) * world.z + m.at(1, 3);
    float w = m.at(3, 0) * world.x + m.at(3, 1) * world.y + m.at(3, 2) * world.z + m.at(3, 3);
    if (w <= 0.01f) return false;
    sx = (x / w * 0.5f + 0.5f) * static_cast<float>(viewportWidth_);
    sy = (1.0f - (y / w * 0.5f + 0.5f)) * static_cast<float>(viewportHeight_);
    return true;
}

void Renderer::clearLevelResources() {
    destroyMesh(terrain_);
    meshes_.clear();
    textures_.clear();
}

} // namespace rcsc
