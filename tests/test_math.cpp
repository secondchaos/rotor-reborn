#include "core/ini_file.hpp"
#include "core/math.hpp"
#include "test_framework.hpp"

using namespace rcsc;

TEST_CASE("math: psx angle conversion") {
    CHECK_NEAR(psxAngleToRadians(4096), kTwoPi, 1e-5);
    CHECK_NEAR(psxAngleToRadians(1024), kPi / 2, 1e-5);
    CHECK_NEAR(radiansToPsxAngle(kPi), 2048, 1e-3);
    CHECK_NEAR(fixed16ToFloat(0x10000), 1.0, 1e-9);
    CHECK_NEAR(fixed16ToFloat(52428800), 800.0, 1e-9);
}

TEST_CASE("math: rotation matrices are orthonormal and composable") {
    Mat3 r = Mat3::rotationY(0.3f) * Mat3::rotationX(-0.7f) * Mat3::rotationZ(1.1f);
    Mat3 identity = r * r.transposed();
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) CHECK_NEAR(identity.m[i][j], i == j ? 1.0 : 0.0, 1e-5);
    // Yaw to the right turns the forward axis (+Z) towards +X.
    Vec3 f = Mat3::rotationY(psxAngleToRadians(1024)) * Vec3{0, 0, 1};
    CHECK_NEAR(f.x, 1.0, 1e-5);
    CHECK_NEAR(f.z, 0.0, 1e-5);
}

TEST_CASE("math: orthonormalize repairs drift") {
    Mat3 r = Mat3::rotationX(0.4f);
    r.m[0][1] += 0.05f;
    r.m[2][2] *= 1.1f;
    r.orthonormalize();
    Mat3 id = r * r.transposed();
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) CHECK_NEAR(id.m[i][j], i == j ? 1.0 : 0.0, 1e-4);
}

TEST_CASE("math: lookAt maps the target onto the view axis") {
    Mat4 v = Mat4::lookAt({0, 0, 10}, {0, 0, 0}, {0, 1, 0});
    Vec3 p = v.transformPoint({0, 0, 0});
    CHECK_NEAR(p.x, 0, 1e-5);
    CHECK_NEAR(p.y, 0, 1e-5);
    CHECK_NEAR(p.z, -10, 1e-4);
}

TEST_CASE("ini: parse, query and serialize") {
    IniFile ini;
    ini.parse("# comment\n[video]\nfullscreen = 1\n width=640 \n[audio]\nvolume = 0.5\n");
    CHECK(ini.getInt("video", "fullscreen", 0) == 1);
    CHECK(ini.getInt("video", "width", 0) == 640);
    CHECK_NEAR(ini.getFloat("audio", "volume", 0), 0.5, 1e-6);
    CHECK(ini.getString("audio", "missing", "x") == "x");
    IniFile copy;
    copy.parse(ini.serialize());
    CHECK(copy.getInt("video", "width", 0) == 640);
}
