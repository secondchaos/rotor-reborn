// Regression tests of the flight model against the documented original
// behaviour (docs/PHYSICS.md).
#include "physics/heli_physics.hpp"
#include "test_framework.hpp"

using namespace rcsc;

namespace {

GroundFunction flatGround(float y = 800) {
    return [y](float, float) { return y; };
}

HeliPhysics restingHeli() {
    HeliPhysics p;
    p.reset({0, 800 - p.geometry.skidHeight, 0}, 0);
    p.mutableState().autoLevel = true;
    return p;
}

} // namespace

TEST_CASE("physics: cyclic curve is sign(x)*x^4") {
    CHECK_NEAR(HeliPhysics::cyclicCurve(0.5f), 0.0625, 1e-6);
    CHECK_NEAR(HeliPhysics::cyclicCurve(-1.0f), -1.0, 1e-6);
    CHECK_NEAR(HeliPhysics::cyclicCurve(0.0f), 0.0, 1e-6);
}

TEST_CASE("physics: maximum lift in normal mode is about 2.0 (weight 1.17)") {
    HeliPhysics p;
    float maxRotor = p.params.engineMaxRpm / p.params.mainRotorRatio;
    float lift = p.liftFor(1.0f, maxRotor, FlightMode::Normal);
    CHECK_NEAR(lift, 2.0, 0.1);
    CHECK(p.liftFor(0.0f, maxRotor, FlightMode::Normal) == 0.0f);
    // stunt mode: symmetric negative lift with the stick down
    CHECK(p.liftFor(0.0f, maxRotor, FlightMode::Stunt) < -3.5f);
    CHECK(p.liftFor(1.0f, maxRotor, FlightMode::Stunt) > 3.5f);
}

TEST_CASE("physics: engine spools up with a first order lag") {
    HeliPhysics p = restingHeli();
    HeliControls c;
    c.throttle = 1.0f;
    p.step(c, flatGround());
    float afterOne = p.state().engineRpm;
    float idle = p.params.engineIdleRpm, max = p.params.engineMaxRpm;
    CHECK_NEAR(afterOne, idle + (max - idle) * 0.25f, 1.0);
    for (int i = 0; i < 40; ++i) p.step(c, flatGround());
    CHECK_NEAR(p.state().engineRpm, max, 5.0);
}

TEST_CASE("physics: idle helicopter stays on the ground") {
    HeliPhysics p = restingHeli();
    HeliControls c;
    for (int i = 0; i < 100; ++i) p.step(c, flatGround());
    const HeliState& s = p.state();
    CHECK(s.onGround);
    CHECK_NEAR(s.position.y + p.geometry.skidHeight, 800, 1.0);
    CHECK_NEAR(s.position.x, 0, 0.5);
    CHECK(!s.rotorStrike);
}

TEST_CASE("physics: full throttle climbs, ceiling holds it") {
    HeliPhysics p = restingHeli();
    p.constraints.ceilingY = -1500;
    HeliControls c;
    c.throttle = 1.0f;
    for (int i = 0; i < 60; ++i) p.step(c, flatGround());
    CHECK(p.state().position.y < 700); // clearly above the ground
    for (int i = 0; i < 600; ++i) p.step(c, flatGround());
    CHECK(p.state().position.y > -1700); // pushed back below the ceiling
}

TEST_CASE("physics: hover throttle keeps the height nearly constant") {
    HeliPhysics p = restingHeli();
    HeliControls c;
    c.throttle = 1.0f;
    for (int i = 0; i < 40; ++i) p.step(c, flatGround());
    // Throttle sets both rpm and blade pitch; lift equals the weight at
    // about 75% stick (pitch 40-41 units, rotor speed factor ~5).
    c.throttle = 0.755f;
    for (int i = 0; i < 250; ++i) p.step(c, flatGround()); // let the climb decay
    float y0 = p.state().position.y;
    for (int i = 0; i < 25; ++i) p.step(c, flatGround());
    CHECK_NEAR(p.state().position.y, y0, 60.0);
}

TEST_CASE("physics: forward cyclic tilts the nose down and flies forward") {
    HeliPhysics p = restingHeli();
    p.mutableState().autoLevel = false;
    HeliControls c;
    c.throttle = 1.0f;
    for (int i = 0; i < 30; ++i) p.step(c, flatGround());
    c.throttle = 0.62f;
    c.pitch = -1.0f; // stick forward
    c.cyclicCentred = false;
    for (int i = 0; i < 10; ++i) p.step(c, flatGround());
    c.pitch = 0;
    c.cyclicCentred = true;
    for (int i = 0; i < 25; ++i) p.step(c, flatGround());
    CHECK(p.state().velocity.z > 1.0f); // +Z is the nose direction
    Vec3 up = p.state().orientation * Vec3{0, -1, 0};
    CHECK(up.z > 0.05f);                 // thrust leans forward
}

TEST_CASE("physics: right roll moves right, right yaw turns right") {
    HeliPhysics p = restingHeli();
    p.mutableState().autoLevel = false;
    HeliControls c;
    c.throttle = 1.0f;
    for (int i = 0; i < 30; ++i) p.step(c, flatGround());
    c.throttle = 0.62f;
    c.roll = 1.0f;
    c.cyclicCentred = false;
    for (int i = 0; i < 8; ++i) p.step(c, flatGround());
    c.roll = 0;
    for (int i = 0; i < 20; ++i) p.step(c, flatGround());
    CHECK(p.state().velocity.x > 0.5f);

    HeliPhysics q = restingHeli();
    HeliControls y;
    y.throttle = 1.0f;
    for (int i = 0; i < 30; ++i) q.step(y, flatGround());
    y.yaw = 1.0f;
    for (int i = 0; i < 10; ++i) q.step(y, flatGround());
    Vec3 nose = q.state().orientation.column(2);
    CHECK(nose.x > 0.1f);
}

TEST_CASE("physics: auto level brings the helicopter back upright") {
    HeliPhysics p = restingHeli();
    HeliControls c;
    c.throttle = 1.0f;
    for (int i = 0; i < 30; ++i) p.step(c, flatGround());
    p.mutableState().orientation = Mat3::rotationZ(0.5f);
    c.throttle = 0.6f;
    for (int i = 0; i < 60; ++i) p.step(c, flatGround());
    Vec3 up = p.state().orientation * Vec3{0, -1, 0};
    CHECK(up.y < -0.98f);
}

TEST_CASE("physics: hitting the ground with the rotor is a strike") {
    HeliPhysics p = restingHeli();
    p.mutableState().orientation = Mat3::rotationZ(1.4f); // almost on its side
    HeliControls c;
    p.step(c, flatGround());
    CHECK(p.state().rotorStrike);
}

TEST_CASE("physics: level locks keep the position") {
    HeliPhysics p = restingHeli();
    p.constraints.lockXZ = true;
    p.mutableState().velocity = {5, 0, 5};
    HeliControls c;
    c.throttle = 1.0f;
    for (int i = 0; i < 20; ++i) p.step(c, flatGround());
    CHECK_NEAR(p.state().position.x, 0, 1e-3);
    CHECK_NEAR(p.state().position.z, 0, 1e-3);
}

TEST_CASE("physics: moveTowardsZero never overshoots") {
    CHECK(moveTowardsZero(1.0f, 3.0f) == 0.0f);
    CHECK(moveTowardsZero(-1.0f, 0.25f) == -0.75f);
    CHECK(moveTowardsZero(0.0f, 1.0f) == 0.0f);
}

TEST_CASE("physics: cyclic response is quantised like the original") {
    // Measured in the original at hover: tiny forward deflection already
    // gives one step, tiny backward deflection none.
    auto accel = [](float pitch) {
        HeliPhysics p;
        p.reset({0, 0, 0}, 0);
        p.mutableState().autoLevel = false;
        p.mutableState().engineRpm = 26000;
        HeliControls c;
        c.throttle = 0.75f;
        c.pitch = pitch;
        c.cyclicCentred = false;
        p.step(c, [](float, float) { return 5000.0f; });
        return p.state().angularVelocity.x;
    };
    CHECK(accel(-0.01f) < -0.5f);
    CHECK_NEAR(accel(0.01f), 0.0, 1e-4);
    CHECK(accel(-1.03f) < accel(-0.5f));
}
