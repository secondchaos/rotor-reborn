#include "physics/collision.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace rcsc {

bool OrientedBox::contains(const Vec3& p) const {
    Vec3 d = rotation.transposed() * (p - center);
    return std::fabs(d.x) <= halfSize.x && std::fabs(d.y) <= halfSize.y && std::fabs(d.z) <= halfSize.z;
}

Vec3 OrientedBox::pushOut(const Vec3& p, float margin) const {
    Vec3 d = rotation.transposed() * (p - center);
    Vec3 h = halfSize + Vec3{margin, margin, margin};
    float px = h.x - std::fabs(d.x), py = h.y - std::fabs(d.y), pz = h.z - std::fabs(d.z);
    if (px <= 0 || py <= 0 || pz <= 0) return {};
    // Leave the box through the nearest face.
    Vec3 local;
    if (px <= py && px <= pz) local.x = d.x >= 0 ? px : -px;
    else if (py <= pz) local.y = d.y >= 0 ? py : -py;
    else local.z = d.z >= 0 ? pz : -pz;
    return rotation * local;
}

void CollisionWorld::clear() {
    floor_.clear();
    boxes_.clear();
    terrain_ = nullptr;
}

std::optional<float> triangleHeightAt(const Triangle& t, float x, float z) {
    // Barycentric coordinates in the XZ plane.
    float d = (t.b.z - t.c.z) * (t.a.x - t.c.x) + (t.c.x - t.b.x) * (t.a.z - t.c.z);
    if (std::fabs(d) < 1e-6f) return std::nullopt;
    float w1 = ((t.b.z - t.c.z) * (x - t.c.x) + (t.c.x - t.b.x) * (z - t.c.z)) / d;
    float w2 = ((t.c.z - t.a.z) * (x - t.c.x) + (t.a.x - t.c.x) * (z - t.c.z)) / d;
    float w3 = 1 - w1 - w2;
    constexpr float kEps = -1e-4f;
    if (w1 < kEps || w2 < kEps || w3 < kEps) return std::nullopt;
    return w1 * t.a.y + w2 * t.b.y + w3 * t.c.y;
}

void CollisionWorld::addFloorMesh(const Mesh& mesh, const Mat4& transform) {
    for (const auto& f : mesh.faces) {
        Triangle t{transform.transformPoint(mesh.vertices[static_cast<size_t>(f.vertex[0])]),
                   transform.transformPoint(mesh.vertices[static_cast<size_t>(f.vertex[1])]),
                   transform.transformPoint(mesh.vertices[static_cast<size_t>(f.vertex[2])])};
        Vec3 n = cross(t.b - t.a, t.c - t.a);
        float len = length(n);
        if (len < 1e-6f) continue;
        // Only (nearly) horizontal faces can be stood on (|n.y| large).
        if (std::fabs(n.y) / len < 0.5f) continue;
        FloorTriangle ft{t, std::min({t.a.x, t.b.x, t.c.x}), std::max({t.a.x, t.b.x, t.c.x}),
                         std::min({t.a.z, t.b.z, t.c.z}), std::max({t.a.z, t.b.z, t.c.z})};
        floor_.push_back(ft);
    }
}

float CollisionWorld::floorHeight(float x, float z, float fromY) const {
    float best = terrain_ ? terrain_->heightAt(x, z) : HeightField::kBaseHeight;
    for (const auto& ft : floor_) {
        if (x < ft.minX || x > ft.maxX || z < ft.minZ || z > ft.maxZ) continue;
        auto h = triangleHeightAt(ft.tri, x, z);
        // Accept surfaces at or below the query point (Y down), allowing a
        // small tolerance so that a resting skid does not fall through.
        if (h && *h < best && *h >= fromY - 24.0f) best = *h;
    }
    return best;
}

std::optional<SphereHit> CollisionWorld::sphereOverlap(const Vec3& center, float radius) const {
    std::optional<SphereHit> result;
    float bestDepth = 0;
    for (const auto& box : boxes_) {
        Vec3 push = box.pushOut(center, radius);
        float depth = length(push);
        if (depth > bestDepth) {
            bestDepth = depth;
            result = SphereHit{push, box.objectIndex};
        }
    }
    return result;
}

} // namespace rcsc
