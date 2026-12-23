#include "physics/collision.hpp"
#include "test_framework.hpp"

using namespace rcsc;

TEST_CASE("collision: triangle height lookup") {
    Triangle t{{0, 100, 0}, {100, 100, 0}, {0, 200, 100}};
    auto h = triangleHeightAt(t, 10, 50);
    CHECK(h.has_value());
    if (h) CHECK_NEAR(*h, 150, 1e-3);
    CHECK(!triangleHeightAt(t, 90, 90).has_value()); // outside
}

TEST_CASE("collision: floor meshes act as ground, terrain below") {
    CollisionWorld world;
    Mesh pad;
    pad.vertices = {{-100, 0, -100}, {100, 0, -100}, {100, 0, 100}, {-100, 0, 100}};
    MeshFace a, b;
    a.vertex = {0, 1, 2};
    b.vertex = {0, 2, 3};
    pad.faces = {a, b};
    world.addFloorMesh(pad, Mat4::translation({0, 700, 0}));
    CHECK_NEAR(world.floorHeight(0, 0, 600), 700, 1e-3);     // standing on the platform
    CHECK_NEAR(world.floorHeight(500, 0, 600), 800, 1e-3);   // next to it: default floor
    CHECK_NEAR(world.floorHeight(0, 0, 760), 800, 1e-3);     // below the platform: ignored
}

TEST_CASE("collision: oriented box push out") {
    OrientedBox box;
    box.center = {0, 0, 0};
    box.rotation = Mat3::rotationY(kPi / 4);
    box.halfSize = {100, 100, 10};
    CHECK(box.contains({0, 0, 0}));
    // The point lies 5*cos(45deg) deep along the thin local Z axis.
    Vec3 push = box.pushOut({0, 0, 5});
    CHECK_NEAR(length(push), 10.0f - 5.0f * std::cos(kPi / 4), 1e-3);
    CHECK(length(box.pushOut({500, 0, 0})) == 0.0f);

    CollisionWorld world;
    world.addObstacle(box);
    auto hit = world.sphereOverlap({0, 0, 0}, 20);
    CHECK(hit.has_value());
    CHECK(!world.sphereOverlap({0, 400, 0}, 20).has_value());
}
