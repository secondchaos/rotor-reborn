#pragma once
// Static level collision: walkable surfaces (triangles that act as floor,
// e.g. landing pads, stadium stands) and solid obstacles (oriented boxes).
#include <optional>
#include <vector>

#include "assets/level_data.hpp"
#include "core/math.hpp"

namespace rcsc {

struct Triangle {
    Vec3 a, b, c;
};

/// Oriented box: centre, rotation (columns = local axes) and half extents.
struct OrientedBox {
    Vec3 center;
    Mat3 rotation;
    Vec3 halfSize;
    int objectIndex = -1;

    bool contains(const Vec3& p) const;
    /// Smallest translation that moves `p` out of the box (zero if outside).
    Vec3 pushOut(const Vec3& p, float margin = 0) const;
};

struct SphereHit {
    Vec3 push;          ///< translation that resolves the overlap
    int objectIndex = -1;
};

class CollisionWorld {
public:
    void clear();
    void setTerrain(const HeightField* field) { terrain_ = field; }

    /// Adds the upward facing triangles of a mesh (in world space) as floor.
    void addFloorMesh(const Mesh& mesh, const Mat4& transform);
    void addObstacle(const OrientedBox& box) { boxes_.push_back(box); }

    /// Highest floor (smallest Y, since Y points down) below `fromY` at x/z.
    /// Terrain is always considered. `fromY` lets the helicopter fly under
    /// bridges: surfaces above the query point are ignored.
    float floorHeight(float x, float z, float fromY) const;

    /// Sphere test against obstacles. Returns the push of the deepest overlap.
    std::optional<SphereHit> sphereOverlap(const Vec3& center, float radius) const;

    size_t floorTriangleCount() const { return floor_.size(); }
    const std::vector<OrientedBox>& obstacles() const { return boxes_; }

private:
    struct FloorTriangle {
        Triangle tri;
        float minX, maxX, minZ, maxZ;
    };
    const HeightField* terrain_ = nullptr;
    std::vector<FloorTriangle> floor_;
    std::vector<OrientedBox> boxes_;
};

/// Height of the plane through triangle `t` at x/z, if x/z lies inside its
/// projection onto the XZ plane.
std::optional<float> triangleHeightAt(const Triangle& t, float x, float z);

} // namespace rcsc
