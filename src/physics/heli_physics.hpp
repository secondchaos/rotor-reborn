#pragma once
// Flight model of the R/C helicopter.
//
// Re-implemented from the behavioural specification in docs/PHYSICS.md
// (derived by observing/analysing the original game). The model is a fixed
// step simulation: one call of step() advances one original game frame. All
// rates are therefore "per frame":
//   * positions in world units, velocities in units/frame,
//   * angles in PSX units (4096 = full turn), angular rates in units/frame.
// World axes: +X right, +Y down, +Z forward (nose direction of the model).
#include <array>
#include <functional>

#include "core/math.hpp"

namespace rcsc {

enum class FlightMode { Normal = 1, Stunt = 2 };

/// Tunable constants (defaults = original values, see docs/PHYSICS.md).
struct HeliParams {
    // engine
    float engineIdleRpm = 4611.83f;
    float engineMaxRpm = 32736.0f;
    float engineAccelFactor = 0.25f; ///< per frame lerp towards target rpm when speeding up
    float engineDecelFactor = 0.5f;  ///< ... when slowing down
    float mainRotorRatio = 9.8f;
    float tailRotorRatio = 1.8f;
    // blade pitch range (PSX angle units): normal and stunt ("idle up") mode
    float pitchLowNormal = 0.0f, pitchHighNormal = 54.0f;
    float pitchLowStunt = -113.78f, pitchHighStunt = 113.78f;
    // lift = sin(p) cos(p) * diameter * chord * (rotorRpm / 512)
    float rotorDiameter = 9.53125f;
    float rotorChord = 0.390625f;
    // weight
    float gravity = 0.10681f;
    float mass = 10.9375f;
    /// Net vertical forces smaller than this are softened (eases hovering).
    float hoverSoftening = 0.969f;
    // rotation
    float tailSensitivity = 15.0f; ///< yaw acceleration = sensitivity * yaw^3
    float vaneYaw = 0.0839f;       ///< weather vane effect on yaw ("TAIL VANE - Y")
    float vanePitch = 0.0610f;     ///< ... on pitch ("TAIL VANE - X")
    Vec3 angularDragMin{0.977f, 0.00214f, 0.00229f};
    Vec3 angularDragQuad{0.00993f, 0.00839f, 0.00993f};
    Vec3 linearDragMin{0.0625f, 0.0547f, 0.0703f};
    Vec3 linearDragQuad{0.000183f, 0.00366f, 0.000183f};
    float groundFriction = 0.5f;
    float tipAcceleration = 0.114f; ///< pushes unsupported skids down while others touch
    float autoLevelRate = 1.0f / 8.0f;
    float autoLevelMinUp = 0.742f;  ///< tilt limit (~42 degrees) with auto level
};

/// Helicopter dimensions used for ground contact (level/chopper variables).
struct HeliGeometry {
    float skidHalfWidth = 50;   ///< SKIDC_LEFTRIGHT
    float skidHeight = 65;      ///< SKIDC_HEIGHT (below the origin)
    float skidFront = 90;       ///< SKIDC_FRONT
    float skidBack = -20;       ///< SKIDC_BACK
    Vec3 rotorCenter{0, -40, 0}; ///< ROTC_*OFFSET
    float rotorRadius = 250;    ///< ROTC_RADIUS
    Vec3 tailPoint{0, 10, -240}; ///< TAILC_*OFFSET
};

/// Control inputs with the original pad conventions.
struct HeliControls {
    float throttle = 0;  ///< 0..1 (collective/throttle stick, centre = 0.5)
    float pitch = 0;     ///< -1 = stick forward .. +1 = back (already curved)
    float roll = 0;      ///< -1 = left .. +1 = right (already curved)
    float yaw = 0;       ///< -1 = left .. +1 = right (linear)
    bool cyclicCentred = true; ///< auto level only acts while the cyclic is released
};

/// Level restrictions ("CHOPPER_LOCK_*", flight envelope).
struct HeliConstraints {
    bool lockXZ = false, lockY = false;
    bool lockPitch = false, lockYaw = false, lockRoll = false;
    float ceilingY = -1500;  ///< MAX_CHOP_HEIGHT (Y is down: smaller = higher)
    float minX = -5000, maxX = 5000, minZ = -5000, maxZ = 5000;
};

struct HeliState {
    Vec3 position;
    Vec3 velocity;
    Vec3 force;               ///< acceleration applied at the end of the frame
    Mat3 orientation;         ///< body -> world
    Vec3 angularVelocity;     ///< body axes X (pitch), Y (yaw), Z (roll)
    Vec3 angularAcceleration;
    float engineRpm = 4611.83f;
    float rotorRpm = 0;
    float tailRpm = 0;
    float lift = 0;
    float throttle = 0;
    float climbRate = 0;      ///< positive = moving up
    FlightMode mode = FlightMode::Normal;
    bool autoLevel = true;
    // contact information of the last step
    std::array<bool, 4> skidOnGround{};
    bool onGround = false;       ///< all skids within 4 units of the floor
    bool rotorStrike = false;    ///< rotor disc or tail touched the ground
    float impactSpeed = 0;       ///< downward speed when the skids touched
    bool touchedDown = false;    ///< skids hit the ground this frame
};

/// Returns the floor height (Y, down positive) under a world position.
using GroundFunction = std::function<float(float x, float z)>;

class HeliPhysics {
public:
    HeliParams params;
    HeliGeometry geometry;
    HeliConstraints constraints;

    void reset(const Vec3& position, float headingRadians);
    /// Advances the simulation by one original frame.
    void step(const HeliControls& controls, const GroundFunction& ground);

    const HeliState& state() const { return state_; }
    HeliState& mutableState() { return state_; }

    /// Local skid contact points (order: right-front, left-front, right-back, left-back
    /// with "front" meaning SKIDC_FRONT).
    std::array<Vec3, 4> skidPointsLocal() const;
    Vec3 localToWorld(const Vec3& local) const { return state_.position + state_.orientation * local; }

    /// The cyclic response curve of the original pad code: sign(x) * x^4.
    static float cyclicCurve(float stick);
    /// Lift produced at a given throttle and rotor rpm (exposed for tests).
    float liftFor(float throttle, float rotorRpm, FlightMode mode) const;

private:
    void updateEngine();
    void updateCyclic(const HeliControls& c);
    void applyWeight();
    void applyVaning();
    void applyLocks(const Vec3& previousPosition);
    void handleGroundContact(const GroundFunction& ground);
    void integrateRotation();
    void integrateTranslation();
    void applyAutoLevel(const HeliControls& c);
    void applyEnvelope();

    HeliState state_;
    std::array<Vec3, 4> previousSkids_{};
    bool havePreviousSkids_ = false;
};

/// Moves `value` towards zero by `amount` without crossing zero.
float moveTowardsZero(float value, float amount);

} // namespace rcsc
