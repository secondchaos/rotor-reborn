#include "physics/heli_physics.hpp"

#include <algorithm>
#include <cmath>

namespace rcsc {
namespace {

/// Smallest drag step of the original fixed point code (10 / 65536).
constexpr float kMinimumDragStep = 10.0f / 65536.0f;
/// Skids closer than this to the floor count as "standing".
constexpr float kStandingTolerance = 3.99f;

float psxSin(float angleUnits) { return std::sin(psxAngleToRadians(angleUnits)); }
float psxCos(float angleUnits) { return std::cos(psxAngleToRadians(angleUnits)); }
float sign(float v) { return v > 0 ? 1.0f : (v < 0 ? -1.0f : 0.0f); }

/// Applies "d = max(min, k * v^2)" drag towards zero.
float applyDrag(float value, float minimum, float quadratic) {
    float d = std::max(minimum, quadratic * value * value);
    return moveTowardsZero(value, std::max(d, kMinimumDragStep));
}

} // namespace

float moveTowardsZero(float value, float amount) {
    if (value > 0) return std::max(0.0f, value - amount);
    if (value < 0) return std::min(0.0f, value + amount);
    return 0.0f;
}

float HeliPhysics::cyclicCurve(float stick) {
    float s2 = stick * stick;
    return sign(stick) * s2 * s2;
}

void HeliPhysics::reset(const Vec3& position, float headingRadians) {
    FlightMode mode = state_.mode;
    bool autoLevel = state_.autoLevel;
    state_ = HeliState{};
    state_.mode = mode;
    state_.autoLevel = autoLevel;
    state_.position = position;
    state_.orientation = Mat3::rotationY(headingRadians);
    state_.engineRpm = params.engineIdleRpm;
    havePreviousSkids_ = false;
}

std::array<Vec3, 4> HeliPhysics::skidPointsLocal() const {
    const HeliGeometry& g = geometry;
    // The original places the skid points at -FRONT / -BACK on the Z axis.
    return {Vec3{g.skidHalfWidth, g.skidHeight, -g.skidFront}, Vec3{-g.skidHalfWidth, g.skidHeight, -g.skidFront},
            Vec3{g.skidHalfWidth, g.skidHeight, -g.skidBack}, Vec3{-g.skidHalfWidth, g.skidHeight, -g.skidBack}};
}

float HeliPhysics::liftFor(float throttle, float rotorRpm, FlightMode mode) const {
    bool stunt = mode == FlightMode::Stunt;
    float lo = stunt ? params.pitchLowStunt : params.pitchLowNormal;
    float hi = stunt ? params.pitchHighStunt : params.pitchHighNormal;
    // blade pitch (whole angle units, like the original)
    float pitch = std::trunc((hi - lo) * throttle + lo);
    // rotor speed factor, quantised like the original (rpm / 64, then / 8)
    float speed = std::trunc(rotorRpm / 64.0f) / 8.0f;
    return psxSin(pitch) * psxCos(pitch) * params.rotorDiameter * params.rotorChord * speed;
}

void HeliPhysics::updateEngine() {
    HeliState& s = state_;
    float t = s.throttle;
    // "Idle up" in stunt mode: both ends of the stick give full rpm.
    if (s.mode == FlightMode::Stunt) t = 2.0f * std::fabs(t - 0.5f);
    float target = (params.engineMaxRpm - params.engineIdleRpm) * t + params.engineIdleRpm;
    float k = target > s.engineRpm ? params.engineAccelFactor : params.engineDecelFactor;
    s.engineRpm += (target - s.engineRpm) * k;
    // The original divides with 1/16 precision.
    s.rotorRpm = std::floor(s.engineRpm / params.mainRotorRatio * 16.0f) / 16.0f;
    s.tailRpm = s.engineRpm / params.tailRotorRatio;
}

void HeliPhysics::updateCyclic(const HeliControls& c) {
    HeliState& s = state_;
    // Rotational authority grows with rotor lift.
    float torque = -1000.0f * s.lift - 0.5f;
    if (s.mode == FlightMode::Stunt) {
        torque = std::clamp(2.0f * torque, -3000.0f, 3000.0f);
        if (s.throttle < 0.5f) torque = -torque; // inverted thrust: keep controls pilot relative
    } else {
        torque = std::min(torque, -1000.0f);
    }
    // Tilt the vector (0, torque, 0) by the stick angles (4 units per full deflection).
    // The original converts the commands to whole angle units, rounding
    // down: forward/left get one more step than back/right and even tiny
    // forward/left deflections give one step (measured, ORIGINAL_MEASUREMENTS.md).
    float a = std::floor(4.0f * c.pitch), b = std::floor(4.0f * c.roll);
    float sinA = psxSin(a), cosB = psxCos(b), sinB = psxSin(b);
    Vec3 v{-sinB * torque, psxCos(a) * cosB * torque, sinA * cosB * torque};
    s.angularAcceleration.x = -v.z;
    s.angularAcceleration.z = v.x;
}

void HeliPhysics::applyWeight() {
    HeliState& s = state_;
    float weight = params.gravity * params.mass;
    float net = weight + s.force.y;
    float threshold = params.hoverSoftening;
    if (std::fabs(net) < threshold) net *= std::sin(0.5f * kPi * std::fabs(net) / threshold);
    s.force.y = net;
}

void HeliPhysics::applyVaning() {
    HeliState& s = state_;
    float speed = length(s.velocity);
    if (speed <= 1e-6f) return;
    Vec3 direction = s.velocity / speed;
    Vec3 bodyX = s.orientation.column(0), bodyY = s.orientation.column(1);
    s.angularAcceleration.y += dot(direction, bodyX) * speed * params.vaneYaw;
    s.angularAcceleration.x -= dot(direction, bodyY) * speed * params.vanePitch;
}

void HeliPhysics::applyLocks(const Vec3& previousPosition) {
    HeliState& s = state_;
    const HeliConstraints& c = constraints;
    if (c.lockPitch) s.angularVelocity.x = s.angularAcceleration.x = 0;
    if (c.lockYaw) s.angularVelocity.y = s.angularAcceleration.y = 0;
    if (c.lockRoll) s.angularVelocity.z = s.angularAcceleration.z = 0;
    if (c.lockXZ) {
        s.velocity.x = s.velocity.z = 0;
        s.position.x = previousPosition.x;
        s.position.z = previousPosition.z;
    }
    if (c.lockY) {
        s.velocity.y = s.force.y = 0;
        s.position.y = previousPosition.y;
    }
}

void HeliPhysics::handleGroundContact(const GroundFunction& ground) {
    HeliState& s = state_;
    auto local = skidPointsLocal();
    std::array<Vec3, 4> world;
    std::array<float, 4> floor;
    for (size_t i = 0; i < 4; ++i) {
        world[i] = localToWorld(local[i]);
        floor[i] = ground(world[i].x, world[i].z);
    }
    if (!havePreviousSkids_) {
        previousSkids_ = world;
        havePreviousSkids_ = true;
    }

    s.touchedDown = false;
    bool anyTouching = false;
    float deepest = 0;
    for (size_t i = 0; i < 4; ++i) {
        float sx = sign(local[i].x), sz = sign(local[i].z);
        bool touching = world[i].y > floor[i];
        if (touching) {
            anyTouching = true;
            size_t opposite = 3 - i; // diagonal skid
            float slope = std::fabs(floor[i] - floor[opposite]) / 8.0f;
            float bounce = std::fabs(world[i].y - previousSkids_[i].y);
            float correction = slope + bounce;
            // Rotate so that the penetrating corner is lifted (sit flat on slopes).
            s.angularVelocity.z -= sx * correction;
            s.angularVelocity.x += sz * correction;
            // Friction proportional to the downward speed, applied per skid.
            float f = s.velocity.y * params.groundFriction;
            if (f >= 0) {
                s.velocity.x = moveTowardsZero(s.velocity.x, f);
                s.velocity.z = moveTowardsZero(s.velocity.z, f);
                s.velocity.y = f;
            }
            deepest = std::max(deepest, world[i].y - floor[i]);
        } else {
            // Unsupported skid: tip towards it.
            s.angularAcceleration.z += sx * params.tipAcceleration;
            s.angularAcceleration.x -= sz * params.tipAcceleration;
        }
        s.skidOnGround[i] = std::fabs(floor[i] - world[i].y) <= kStandingTolerance || touching;
    }
    if (anyTouching && !s.onGround) {
        s.touchedDown = true;
        s.impactSpeed = -s.climbRate;
    }
    s.onGround = std::all_of(s.skidOnGround.begin(), s.skidOnGround.end(), [](bool b) { return b; });
    if (deepest > 0) {
        s.position.y -= deepest;
        if (s.velocity.y > 0) s.velocity.y = 0;
    }
    previousSkids_ = world;
    for (auto& p : previousSkids_) p.y -= deepest;

    // Rotor disc and tail strike detection.
    const HeliGeometry& g = geometry;
    std::array<Vec3, 5> strikePoints = {g.rotorCenter + Vec3{g.rotorRadius, 0, 0}, g.rotorCenter - Vec3{g.rotorRadius, 0, 0},
                                        g.rotorCenter + Vec3{0, 0, g.rotorRadius}, g.rotorCenter - Vec3{0, 0, g.rotorRadius},
                                        g.tailPoint};
    s.rotorStrike = false;
    if (g.rotorRadius <= 0) return; // helicopters without strike data cannot crash
    for (const auto& p : strikePoints) {
        Vec3 w = localToWorld(p);
        if (w.y > ground(w.x, w.z)) s.rotorStrike = true;
    }
}

void HeliPhysics::integrateRotation() {
    HeliState& s = state_;
    s.angularVelocity += s.angularAcceleration;
    for (int axis = 0; axis < 3; ++axis)
        s.angularVelocity[axis] = applyDrag(s.angularVelocity[axis], params.angularDragMin[axis], params.angularDragQuad[axis]);
    // Rotation in the body frame: M = M * Rx * Ry * Rz.
    s.orientation = s.orientation * Mat3::rotationX(psxAngleToRadians(s.angularVelocity.x)) *
                    Mat3::rotationY(psxAngleToRadians(s.angularVelocity.y)) *
                    Mat3::rotationZ(psxAngleToRadians(s.angularVelocity.z));
    s.orientation.orthonormalize();
}

void HeliPhysics::integrateTranslation() {
    HeliState& s = state_;
    s.velocity += s.force;
    for (int axis = 0; axis < 3; ++axis)
        s.velocity[axis] = applyDrag(s.velocity[axis], params.linearDragMin[axis], params.linearDragQuad[axis]);
}

void HeliPhysics::applyAutoLevel(const HeliControls& c) {
    HeliState& s = state_;
    if (!s.autoLevel) return;
    auto& m = s.orientation.m;
    // Measured: the original's "stick released" test looks at the other
    // stick, so in practice auto level also works while the cyclic is held.
    (void)c;
    {
        // Decay the terms that couple the body up axis with world up.
        m[0][1] -= m[0][1] * params.autoLevelRate;
        m[1][0] -= m[1][0] * params.autoLevelRate;
        m[1][2] -= m[1][2] * params.autoLevelRate;
        m[2][1] -= m[2][1] * params.autoLevelRate;
    }
    if (s.mode != FlightMode::Stunt && m[1][1] < params.autoLevelMinUp) m[1][1] = params.autoLevelMinUp;
}

void HeliPhysics::applyEnvelope() {
    HeliState& s = state_;
    const HeliConstraints& c = constraints;
    if (s.position.y < c.ceilingY) {
        s.position.y += (c.ceilingY - s.position.y) / 8.0f;
        if (s.velocity.y < 0) s.velocity.y = 0;
    }
    if (s.position.x > c.maxX) s.position.x -= (s.position.x - c.maxX) / 16.0f;
    if (s.position.x < c.minX) s.position.x += (c.minX - s.position.x) / 16.0f;
    if (s.position.z > c.maxZ) s.position.z -= (s.position.z - c.maxZ) / 16.0f;
    if (s.position.z < c.minZ) s.position.z += (c.minZ - s.position.z) / 16.0f;
}

void HeliPhysics::step(const HeliControls& controls, const GroundFunction& ground) {
    HeliState& s = state_;
    Vec3 previousPosition = s.position;
    float previousY = s.position.y;

    // Auto level acts on the orientation when the pad is polled.
    applyAutoLevel(controls);

    // commands
    s.angularAcceleration = {};
    s.angularAcceleration.y = params.tailSensitivity * controls.yaw * controls.yaw * controls.yaw;
    s.throttle = std::clamp(controls.throttle, 0.0f, 1.0f);

    updateEngine();
    s.lift = liftFor(s.throttle, s.rotorRpm, s.mode);
    // Thrust along the body's up axis (-Y).
    s.force = s.orientation * Vec3{0, -s.lift, 0};
    updateCyclic(controls);

    // Ground effect: a tiny extra lift close to the floor.
    float height = std::fabs(s.position.y - ground(s.position.x, s.position.z));
    if (height > 0.5f) {
        float g = std::floor(400.0f / height) / 16.0f;
        s.force.y -= g * g / 64.0f;
    }
    applyWeight();

    s.position += s.velocity; // uses last frame's velocity (original order)
    applyVaning();
    applyLocks(previousPosition);
    handleGroundContact(ground);
    integrateRotation();
    integrateTranslation();

    s.climbRate = previousY - s.position.y;
    applyEnvelope();
}

} // namespace rcsc
